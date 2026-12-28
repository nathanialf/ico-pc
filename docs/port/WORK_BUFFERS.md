# The post effects' work buffers

The targets `staticBlur.c`'s effects and the screen softening draw through on their way back into
SCENE, their sizes at each frame width, the glow chain's rectangles in them, the column the glow's
blur leaves on a frame wider than the PS2's, what stays in them from one frame to the next, the
glow a tick's later presents paste from its first, the work clear that shows a texel read before it was drawn, and how the puddle's ripples sample their
reflection block between ticks, and where the crack filler is drawn (after lists 4-6), and
(not work buffers, kept here because RENDER.md is at its size cap) how a screen sprite redrawn under
a new key between ticks is paired, how desktop Vulkan decides on the local reads at start, how
the shadow count is read from the stencil in one draw (and its colour left unstored while it is
made), how the shadow levels are composited above
1x, which passes leave a depth neither loaded nor stored (the store plan) or begin without it (DATE's passes), where the stencil is loaded and stored (the shadow window), which passes load and store only the tiles their draws touch (the pass area), a source that holds only its clear read as its colour, which full-frame reads stay at a large
scale, and how the screen-prim triangles draw without the sprite planes (issue 161). The sprites themselves are drawn by the GS
sprite model ([RENDER_POST.md](RENDER_POST.md#post-passes), "The staticBlur sprites").

## Files

| File | What it holds |
| --- | --- |
| `port/render/rd_core.c` | the targets' sizes (`namedTargetDesc`), their scale (`rd__target_scale_of`: the work buffers at their GS size at every scale), their creation (`createNamedTargets`) |
| `port/render/rd_upload.c` | the clear of a new target (`rd__clear_new_targets`) and the work clear (`workClear`) |
| `port/render/rd_blur.c` | the strip over the glow's left edge (`rd__glow_edge_strip`) |
| `port/render/rd_blur_border.c` | the strip drawn after the blur's first pass (`glowEdge`, from `rd__blur_post_sprite`) |
| `port/render/rd_glow_hold.c` | the glow between ticks: WORK3 kept in WORK3_HELD at a tick's first present, the chain skipped and the copy pasted at its later ones (`rd__glow_hold`) |
| `ico2/sugipon/src/staticBlur.c` | the effects, their rectangles in the PS2's numbers and the port's widening (`SB_X`, `sbShrinkAt`, `sbShrinkSpan`, `sbWorkRect`) |
| `port/render/rd_crack_fill.c` | the crack fill armed at the fog and drawn after lists 4-6 where `rd__crack_fill_place` puts it (`rd__crack_fill`, `rd__crack_fill_at`, `rd__crack_fill_in_pass`, `rd__crack_fill_late`) |
| `port/render/rd_profile.c`, `port/render/rd_local_probe.c` | the desktop's local reads (`RdProfile.desktopLocal`) and their start-up cost probe (`rd__local_probe`) |
| `ico2/sugipon/src/puddle.c`, `port/render/rd_interp.c` | the ripples' texture shift between ticks (`drawRipples`; `reprojStShift`) |
| `port/render/rd_replay.c`, `port/render/rd_shadow_one.c`, `port/render/rd_shadow_selftest.c`, `port/shaders/blit.hlsl` | the shadow count in one draw (`shadowCountOne` picks the destination, `rd__shadow_one_draw` draws `shadow_count_ps`) and its start-up self-test (`rd__shadow_selftest`) |
| `port/render/rd_msaa_shadow.c` | the shadow count under MSAA: the volumes and the seven draws on SCENE_MS's own depth and stencil, its colour resolved into the count target, and its self-test ([MSAA.md](MSAA.md#the-shadow-count-in-the-epoch)) |
| `port/render/rd_fx_plan.c`, `port/render/rd_profile.c` | the shadow composites above 1x: one bilinear tap unless `RdProfile.shadowBspline` (`rd__sprite_above1x`) |
| `port/render/rd_interp.c`, `ico2/common/src/layout_texture.c` | the same screen sprite under another key in each tick (`pairSame` in `unmatchedPass`); the load screen's bars (`LT_HOST_KEY`) |
| `port/render/rd_pass_area.c`, `port/render/rd_replay.c`, `port/rhi/vk/vk_cmd.c` | the pass area: the commands' boxes before the walk (`rd__pass_area_scan`, from `rd__store_plan_scan`), each pass's area (`rd__pass_area_begin` from `beginPass`), the end of its commands (`rd__pass_area_due`), the render area and the cut scissors (`rhi_cmd_begin_render_pass`, `rhi_cmd_set_scissor`) |
| `port/render/rd_date_cut.c`, `port/render/rd_date_cut.h`, `port/render/rd_store_plan.c` | DATE's passes without the depth: the rule (`rd_date_cut_step`), the scan (`rd__date_cut_scan_cmd`, from `rd__store_plan_scan`), each draw's depth (`rd__date_cut_depth`, from `prepareDrawEx`), the DATE snapshot and its reasons (`rd__date_snapshot`) |
| `port/render/rd_shadow_box.c`, `port/render/rd_shadow_box.h`, `port/render/rd_shadow_one.c` | the shadows over the volumes' box: the scan's sources and composites (`rd__shadow_box_scan_cmd`, from `rd__store_plan_scan`), the count's box from the strips and the one draw's clear and scissor (`rd__shadow_box_count_area`), the composites' scissor and DATE area (`rd__shadow_box_screen`, from `doScreen`) |
| `port/render/rd_date_one.c`, `port/render/rd_date_one.h` | one DATE set-up for the shadow composites: the bound and the group rule (`rd_date_one_alpha`, `rd_date_one_keeps`, `rd_date_one_step`), the scan (`rd__date_one_scan_cmd`, from `rd__shadow_box_scan_cmd`), the held set-up's serial (`rd__date_one_held`, from `rd__date_snapshot` and `rd__replay_date_take`); the empty composites' skip is `rd__shadow_box_empty_skip` ([RENDER_POST.md](RENDER_POST.md#one-date-set-up-for-the-shadow-composites)) |
| `port/render/rd_stencil_selftest.c`, `port/render/rd_stencil_selftest.h`, `port/render/rd_shadow.c` | the stencil outside the shadow window: the decision (`rd__stencil_cut_forced`, read by `rd__stencil_ops_packed`), its start-up self-test (`rd__stencil_cut_selftest`), the passes' counters and the tests' poison (`rd__stencil_cut_pass`) |
| `port/render/rd_store_plan.c`, `port/render/rd_replay.c`, `port/render/rd_profile.c` | the store plan: the scan before the walk (`rd__store_plan_scan`), each pass's depth ops (`rd__store_plan_pass` from `beginPass`), the walk's command count (`g_rdStoreOrd`), the profile's `storePlan` |

## Sizes per frame width

The frame is W GS pixels wide (the [native frame](DISPLAY.md#the-native-frame): 512 at 4:3, 688
at 16:9, 832 at 2340 x 1080, 848 at 2364 x 1080, up to 2560). The work buffers keep the PS2's
size per 512 columns of the frame (`port/render/rd_core.c` (`namedTargetDesc`)):

| target | PS2 | at W |
| --- | --- | --- |
| WORK0, WORK3 | 256 x 128 | W / 2 x 128 |
| WORK1, AA0, SHADOW0 | 256 x 256 | W / 2 x 256 (the glow uses its top 128 rows) |
| AA1, FEED128, FEED_HELD, AURA_TAP, SHADOW1 | 128 x 128 | W / 4 x 128 |
| WORK3_HELD | (none: the host's) | W / 2 x 128, WORK3's |
| WORK2_PAD | 256 x 64 | W / 2 x 64 |
| SHADOW2 | 64 x 64 | W / 8 x 64 |
| WORK2, AURA_WORK, DATE_SNAPSHOT | the frame | W x H, the scene's scale (WORK2 the GS size with its own depth on the PowerVR class above 1x: the resolve of a 4-sample colour and depth, transient, that live in the lamps' pass only, [RENDER_LAMPS.md](RENDER_LAMPS.md#the-lamps-glow-for-less)) |

At 848 the W / 2 buffers are 424 wide and the W / 4 ones 212. A sprite into a buffer B GS pixels
wide covers pixel x when `x0 <= o + 16 x < x1` with `o = 16 (2048 - B / 2)` (12.4 units), and
samples `U(X) = u0 + (X - x0) (u1 - u0) / (x1 - x0)`, truncated; LINEAR weighs texels
`(U - 8) >> 4` and the next by the fraction `(U - 8) & 15`.

## The glow chain at a wide frame

`makeFullScreenFlareAfter` (list 7, the flare and the bloom) reduces WORK2 into WORK0, runs
`blur(n)` for n = 10 .. 19, blurs WORK0 into WORK3 (`eyeBlur`), and `pasteFullScreenFlare` pastes
WORK3 over SCENE (where its start-up self-test passed, through `fx_paste_ps`, the paste's path of
`fx_frame_ps` alone: the same bytes, [RENDER_POST.md](RENDER_POST.md#the-glows-paste-by-its-own-entry)).
`blur(n)` is two sprites:

- pass 1, WORK0 into WORK1: the rect shrunk by `rm = n + 6` sixteenths, the UV from 8;
- pass 2, WORK1 into WORK0: the rect whole, the UV shrunk by `um = n + 6`.

On the PS2 both shrinks are at the right and bottom edges: pass 2's UV stops short of the columns
and rows pass 1 did not draw. The port keeps the PS2's slope on a wider buffer and anchors each
shrink at the 4:3 part's left edge, `a = W / 4 - 128` buffer pixels in (`sbShrinkAt`): pass 1's
rect and pass 2's UV both start `s = (16 a d + 2048) / 4096` sixteenths further right. Pass 1
then leaves WORK1's columns `0 .. ceil(s / 16) - 1` undrawn, and pass 2's pixel 0 samples
`U - 8 = s`, which weighs them:

| W | WORK1 | a | s for n = 10 .. 19 | WORK1 columns left | pass 2's pixel 0 |
| --- | --- | --- | --- | --- | --- |
| 512 | 256 | 0 | 0 | none | texel 0, which pass 1 drew |
| 688 | 344 | 44 | 3 .. 4 | 0 | texel 0 at 13/16 .. 12/16 |
| 832 | 416 | 80 | 5 .. 8 | 0 | texel 0 at 11/16 .. 8/16 |
| 848 | 424 | 84 | 5 .. 8 | 0 | texel 0 at 11/16 .. 8/16 |
| 2048 | 1024 | 384 | 24 .. 38 | 0 .. 1, 0 .. 2 | texel 1 at 8/16 .. texel 2 at 10/16 |
| 2560 | 1280 | 512 | 32 .. 50 | 0 .. 1 up to 0 .. 3 | texel 2 at 16/16 .. texel 3 at 14/16 |

The phone's dump (848 wide) records exactly these: pass 1 rects from 29381 .. 29384 with
`o = 29376`, pass 2 UVs from 13 .. 16. Every other sprite of the chain covers its buffer from pixel
0 (the reduction, pass 2, the eye blur, the WORK0 fill, the paste), and the right edge reads only
drawn texels, as on the PS2. Nothing else of the glow draws WORK1's column 0 but the sun's shrink
(`eyeBlur` with the sun on screen: WORK3 around the sun into WORK1's columns `0 .. W / 8 - 1`, rows
0 .. 31, after the blur), so on a wide frame the column holds whatever drew it last: the cleared
texture after the targets were made, or the opening's sun, kept through every room after it. Each
pass 2 weighs it into WORK0's column 0 at half or more, each pass 1 carries that a column further
in, and the paste spreads WORK3's columns 0 .. 10 over about twenty GS columns: a strip of an
earlier picture down the left edge, rows 0 .. 31 of the buffer being the top quarter of the
screen. On the phone it reached 12 output columns and rows 0 .. 277 of 1080, and a replay of the
same dump (fresh targets) did not show it.

The blur fold (`RdProfile.blurFold`) draws a pair as one pass and computes pass 1's texels in the
shader; on a wide frame it reads the column as the glow's edge strip leaves it
([The blur fold on a wide frame](#the-blur-fold-on-a-wide-frame)).

The depth of field (`depthField`) has the same anchor on its six passes and leaves columns 1 .. 2
of its buffers holding an earlier pass of the same frame (its copies draw from column 1, the
PS2's one-pixel border); it reads WORK1's column 0 (`copyToWork2`, 4/16) and WORK0's (the paste,
6/16) at every width, as the PS2 reads the VRAM there. The aura's alpha copy leaves WORK0's rows
112 .. 127 on the NTSC disc and its feedback clears FEED128's rows 112 .. 127 after reading them,
the PS2's own order. The rects and UVs of every sprite of a frame are in its
`rd_replay_tool DUMP x --list --no-device` output, from which the covered and read texels follow by
the rules above.

## The glow's left edge

After pass 1 of `blur(n)` on a wide frame, the replay draws the columns it left as its first drawn
column (`port/render/rd_blur_border.c` (`glowEdge`), `port/render/rd_blur.c`
(`rd__glow_edge_strip`)). The strip is taken for a FLARE or BLOOM sprite from one work buffer into
another, at scale 1, with its U from 8 and its rect starting 1 to 64 sixteenths right of the
target's pixel 0: its rect `{o, y0, x0, y1}` (pixels `0 .. n - 1`, `n = ceil((x0 - o) / 16)`), its
U `u0 = u1 =` the U the sprite has at pixel n, its rows and V the sprite's. In the GS model each
strip pixel reads the texels pass 1's column n reads at the same weights, so WORK1's columns
`0 .. n - 1` are column n's bytes and pass 2 reads this frame's glow there. No sprite of a 4:3
frame qualifies (s is 0), so 4:3 is unchanged by it (the camera's picture: the console's except
inside triangles it dropped, [DIVERGENCES.md](DIVERGENCES.md) VD-29); the rest of a wide frame's
WORK1 is untouched, and its 4:3 columns are as before. The strip is drawn through
`rd__replay_blur_sprite_draw` with a record of its own, in pass 1's state, so the recorded frame
and a dump of it hold the game's sprites alone and an old dump replays with the strip. One line
for each of the first four frame widths:

```
rd: glow: on a frame 848 GS pixels wide the blur's first pass leaves WORK1's column 0 undrawn (its rect anchored at the 4:3 part) and its second pass reads them: drawn as column 1 of this frame, not kept from an earlier one (issue 129; reported once a width)
```

Under the glow's blur in two passes (`port/render/rd_glow_blur.c`, off by default,
[RENDER_POST.md](RENDER_POST.md#the-glows-blur-in-two-passes), VD-33) no pass 1 and no strip is
drawn: the across pass writes WORK1's top WORK0-height rows, every column (the kernels the CPU
composes take the strip's columns as the strip leaves them), and WORK1 ends holding that pass, not
the chain's last pass 1. Only a lamps plan, or a whole plan the scan saw no later reader of WORK1
in, takes it; the next frame's chain writes every WORK1 texel its pass 2 weighs before reading it,
as before.

`rd__set_glow_edge_fill(false)` (tests; `rd_replay_tool --no-glow-edge`) draws the glow as
recorded; `rd__glow_edge_count` counts the strips (ten a glow frame at a wide frame, less the pairs
the blur fold draws as one pass: those draw no pass 1 and so no strip).

## The blur fold on a wide frame

The blur fold (`RdProfile.blurFold`: every device class but Mali; `[dev] blur_fold` overrides) draws a pair of `blur(n)` as one pass into WORK0 through `fx_blur2_ps`, which computes
each WORK1 texel pass 2 weighs from WORK0 as pass 1 writes it ([RENDER.md](RENDER.md#the-replay),
"The blur pair fold"; `port/render/rd_replay_tiler.c` (`rd__replay_blur_fold`, `blurFoldFirst`,
`blurFoldOk`), `port/shaders/fx_sprite.hlsl` (`fx_blur2_ps`); two pairs a pass where the next
pair folds too, `fx_blur4_ps`, under the lamps' `RD_LAMPS_FOLD4`:
[RENDER_LAMPS.md](RENDER_LAMPS.md#the-lamps-glow-for-less)). On a frame wider than 512 GS
pixels pass 1's rect starts `d` sixteenths right of WORK1's pixel 0, so it covers from column
`cx0 = ceil(d / 16)` (1 at 16:9), while pass 2's first pixel weighs column 0 (13/16 at 16:9): a
fold that took only taps inside pass 1's coverage would fold no pair there.

Those columns are not left as an earlier frame had them: the glow's edge strip
([The glow's left edge](#the-glows-left-edge)) draws columns `0 .. cx0 - 1` after every pass 1
drawn as a pass, each texel pass 1's texel at column `cx0` on its row (the strip's `n` is `cx0`
whenever its scissor starts at column 0). So the fold now counts the texels that hold pass 1's
bytes from column 0 when the strip applies (`BlurFoldPass.first`, from
`rd__replay_glow_edge_columns`), and `fx_blur2_ps` reads a tap left of `cx0` as pass 1's pixel at
`cx0` (`DrawCB.mode.w`, AREF elsewhere; the fold has no alpha test). Reading WORK1 itself there
would not do: a folded pair draws no strip, so WORK1's columns hold the previous pair's strip (or
an earlier frame's), not this pass 1's. Without the strip (`--no-glow-edge`) the taps there would
read texels no draw of this frame wrote, and such a pair is drawn as two passes.

Why WORK1 ends with the chain's bytes: a pair folds only when the next pair's pass 1 leaves its
bytes in every texel this one would have (columns `first .. cx1`, rows `cy0 .. cy1`, its own
coverage and strip), by induction in every texel of the first pair after it drawn as two passes,
whose pass 1 (and strip) writes them before its pass 2 reads WORK1; the chain's last pair is
always drawn as two passes. A texel outside is written by no folded pair either way. Equal
coverage is not needed; a subset is enough by the same induction.

The pairs a chain of ten folds (`rd_replay_tool DUMP x --stats`: `blur pairs folded N`), from the
geometry of `staticBlur.c` `blurPass` (`sbShrinkAt`, `sbShrinkSpan`) and pinned by `rd_blur_test`'s
`blur_fold_wide` shard:

| frame | WORK1 | pass 1 columns (cx0 .. cx1) | pass 2's taps | folded |
| --- | --- | --- | --- | --- |
| 512 (4:3) | 256 | 0 .. 254 | 0 .. 254 | 9 |
| 688 (16:9) | 344 | 1 .. 342, strip on column 0 | 0 .. 342 | 9 |
| 2048 (48:9) | 1024 | 2 or 3 .. 1021, then .. 1020 from blur(14) | 1 .. 1021 | 8 |
| 2560 (60:9) | 1280 | 2 to 4 .. 1276, then .. 1275 from blur(16) | 2 .. 1276 | 8 |

At 48:9 and 60:9 one pair's next pass 1 covers one column fewer on the right (blur(13) and
blur(15)); that pair is drawn as two passes, and the column it leaves stays its bytes as in the
unfolded chain.

The fold looks for a pair at every staticBlur sprite, so after a pair drawn as two passes it also
sees pass 2 of `blur(n)` and pass 1 of `blur(n + 1)`, the same shape with WORK0 as the
intermediate. Folded, that draws pass 1 of `blur(n + 1)` without the strip after it, and the next
pass 2 would read the strip's columns as an earlier pass left them; so a fold whose drawn pass the
strip would follow is refused. Without that rule the true pairs at 16:9 were refused (their tap
on column 0) and the nine shifted ones folded (`--stats` `blur pairs folded 9`, the glow's
WORK1 passes one each): exact only where the strip's columns happen to hold the same bytes
from pass to pass. With the strip off (`--no-glow-edge`) the shifted pairs may fold: nothing
draws those columns in the frame either way.

A pair drawn as two passes where the profile folds is logged once a WORK1 width and reason:

```
rd: blur fold: WORK1 344x256: a pair drawn as two passes (the chain's last pair) after 9 folded in this replay; pass 1 draws columns 1..342, holds its bytes from column 0 (reported once a width and reason)
```

(the reasons: `the chain's last pair`, `the glow's edge strip follows its pass 2`, `pass 2 weighs
a WORK1 texel pass 1 does not leave its bytes in`, `the next pair's pass 1 leaves its bytes in
fewer WORK1 texels`).

## What stays from one frame to the next

Every named target is cleared when it is made (`clearPending`, `rd__clear_new_targets`: colour 0,
depth 1.0), which happens at start, at a new scene scale (`rd__apply_display`, `recreateTargets`)
and at a new frame width (`rd_reset_scene`, from `ico2/seki/src/GsBase.c` when the game latches
another `gsFrame.w`; `port/render/rd_core.c`). One line each time, for the first eight:

```
rd: work targets: 19 named targets made and cleared (the frame 848 GS pixels wide): what the work buffers held from earlier frames is gone (reported for the first 8)
```

Between those, a target holds its last frame's texels. The frame reads them by design in DISPLAY
(the motion blur and the keep pass), FEED128 (the aura's feedback) and their held copies
DISPLAY_HELD and FEED_HELD (a tick's later presents, [DISPLAY.md](DISPLAY.md)), and WORK3_HELD, the
glow of a tick's first present that its later presents paste
([The glow between ticks](#the-glow-between-ticks)); the motion blur's
Smooth accumulator is a texture of its own, not a target, and the RGBA8 target it resolves into is
drawn before the sprite reads it ([RENDER_POST.md](RENDER_POST.md#the-motion-blur-under-smooth)). Anywhere
else, a texel read before the frame drew it is a bug of this kind.

### After a save state's load

A load ([PLATFORM.md](PLATFORM.md#saving-and-loading)) puts back the game's own copy of the
latch above with the rest of its data, so `gsb_HostSceneRelatch` clears it: the next frame's
latch calls `rd_reset_scene` and every named target is made and cleared again, as at a new frame
width, so no work buffer carries the picture from before the load. The load also signals a camera
cut (`ico_video_camera_cut`) at once and at the next poll, when the first restored frame is the
one being recorded, so the presenter does not blend the old picture into the restored one; the
loaded textures get new serials (`tex_HostReserialAll`) and every VU mesh is retired with the
mesh generations moved above the saving run's (`rd_drop_vu_meshes`, `port/render/rd_mesh.h`), so
each is built again from the restored packets.

## The glow between ticks

Above Frame rate Original every present of a tick replays the whole frame, so the glow's chain
([The glow chain at a wide frame](#the-glow-chain-at-a-wide-frame): the mask SCENE into WORK2 with
`fillWork2`'s band and the sun's fans, the reduction into WORK0, the ten blur pairs, the eye blur
into WORK3 with the sun's ghosts, shrink and tint, the WORK0 alpha fill) ran at each present, 20
passes at 4:3 2x with the blur fold, 17 of them on the work buffers (`rd_replay_tool --stats
--pass-times` on the godrays dump rd-01077: `glow 20 passes`, the three on SCENE `cleanUpFB`'s two
and the paste). `port/render/rd_glow_hold.c` (`rd__glow_hold`, from `rd__interp_frame` after the
feedback head copies):

- a tick's first present draws the chain and copies WORK3 into WORK3_HELD (WORK3's size, made with
  the named targets, never cleared by the work clear) right after the chain's last write of WORK3;
- its later presents turn the chain's draws into no-ops (the FLARE, BLOOM and EYE_BLUR sprites and
  the screen draws into WORK0, WORK1, WORK2, WORK2_PAD or WORK3 in the chain's list) and copy
  WORK3_HELD back into WORK3 in the last one's place: one 256 x 128 copy for 17 passes. The flare's
  draws into SCENE (`cleanUpFB`), the paste, the depth of field and the motion blur run as ever.
- the mask's no-op keeps its place for SCENE's outer columns ([RENDER_POST.md](RENDER_POST.md),
  "SCENE's outer columns"): the fog arms their repeat for the frame's first post sprite that
  samples SCENE, the mask when the chain is drawn, so the paste lands on the repeated columns.
  `rd__glow_hold` marks the mask's `RDC_NOP` (its `b[6]`) and the list loop's `RDC_NOP` case
  (`rd__glow_hold_nop`, `rd__scene_border_due`) does the repeat there. The crack fill's walk
  (`rd__crack_fill_at`) takes that `RDC_NOP` as the mask it was (`rd__glow_hold_mask`), so a fill
  not yet placed lands before it, as before the mask: an `RDC_NOP` is a state command to the fill's
  placement, which would hold the fill to the next command, after the repeat, and fill the
  repeated columns by their own depth (issue 102's v4251: one texel, one level). Before, a held present
  repeated them at the next sprite that samples SCENE (after the paste: column 2 with the glow
  over columns 0 and 1) or, in the measured moving pair, not at all (the game's own columns left),
  on every frame wider than 512 GS pixels: SCENE's texel columns 0-3 and W-4 .. W-1 at 2x differed
  from the chain drawn by up to 10 levels on a still tick (issue 102's v4251) and up to 121 in
  motion (the owner's gate v97707), outside the picture the present shows on those frames.

The later presents' glow is the tick's first present's: the same bytes on a still tick (the chain is
a function of the frame), and during a pan the halo half a tick's pan behind the scene, near the
glow's bright regions only, as the motion blur's old frame and the aura's feedback already are. The
chain is drawn after all at a later present when another draw reads one of its buffers before
drawing into it (the sun's glare onto SCENE from WORK1, `eyeBlur` mode 1), without this tick's copy
(a target made again since), under Options > Effects > Glow between frames: Smooth (`RdSettings.glowSmooth`, outcome
`RD_GLOW_SMOOTH`, text `glow redrawn (Glow between frames: Smooth)`), and under `[dev] glow_redraw
= true` (`ICO_RD_GLOW_REDRAW=1`), the A/B, whose first presents make no copy. The environment switch
decides when it is set to `1` or `0` (`0` holds the glow under a Smooth row); otherwise the row
decides, read at every present. The depth of field's copies leave column 0 of WORK0 and WORK1
undrawn ([The glow chain at a wide frame](#the-glow-chain-at-a-wide-frame)): at a held present it
reads the chain's column 0 of the tick's first present there, part of the held glow. That is the
general rule's one known case: any write into one of the chain's buffers counts as covering it,
because the scan cannot decide which texels a draw covers or a sampling draw reads (both follow
from the replay's transforms and UVs), so a partial write followed by a wider read reads, outside
the write, what earlier presents left there: the same bytes as a redraw on a still tick, the
tick's first present's during a pan, as the held glow itself. An exact rule would draw the chain
at every present with the depth of field. The still
re-present ([DISPLAY.md](DISPLAY.md#interpolation-between-ticks)) hashes the frame before this edit:
two presents of a tick whose frames hash alike paste the same glow, held or drawn by the first.
Event lines: the 10 s summary's

```
rd: interp: glow between ticks: held: N later presents pasted the tick's glow without its chain; the chain drawn at A first presents, B later ones with [dev] glow_redraw, F later ones with Glow between frames: Smooth, C without this tick's copy, D whose other draws read its buffers; E presents without a glow
```

and the `window:` uploaded-KB line's `; N between-tick pictures pasted the tick's glow without its
chain ([dev] glow_redraw)`. ctest `rd_replay_tool_glow_hold` and `docs/port/evidence/perf/v2-ab.sh`
are the A/B ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

## The glow's buffers under the light plan

At every scale (Original's 1x included) a glow frame without light in its chain is not drawn
([RENDER_POST.md](RENDER_POST.md#the-glow-where-it-adds-light)), so the work buffers are left as
the chain would have left them in colour:

| buffer | the chain leaves | the plan leaves |
| --- | --- | --- |
| WORK2 | RGB 0, the mask's alpha (192 on the marked background) | a lazy clear (0, 0, 0, 0) |
| WORK2_PAD | the band's fill (0, 0, 0, 192) | a lazy clear of that colour |
| WORK0 | RGB 0 (the last blur pass covers it), `pasteWork0ToFB`'s alpha | a lazy clear of that colour, drawn first by the next sprite that touches WORK0 (the aura's: the load op of its pass) |
| WORK1 | RGB 0 over the first blur pass's rect, its glow edge strip and the sun's shrink, the blurred alpha there | that pass and the shrink drawn untextured in their source's colour: RGB 0 there, alpha 0; the rest as it was; the first pass not drawn when a dark plan left that rect zero and nothing wrote WORK1 since |
| WORK3 | RGB 0 (the eye blur covers it), the eye blur's and the ghosts' alpha | a lazy clear (0, 0, 0, 0); a clear when the glow hold copies it |
| WORK3_HELD | the hold's copy of WORK3 | the copy of the plan's WORK3 |
| AA0, AA1 | the softening's copies of SCENE, its alpha the paste's | the same RGB, SCENE's alpha without the paste |

A lazy clear (`port/render/rd_glow_light.c`) is drawn only where something could see the
difference: before a later sprite of the same replay that touches the buffer (as a pending clear,
so the load op of that sprite's pass when it draws into the buffer), at the start of a later
replay whose first touch of the buffer is not a write covering it (a covering sprite or a clear:
the next frame's fill, band, eye blur or reduction), and before a read of the buffer outside a
replay (the replay tool's `--target` and `--pass-dump`, the
tests; `rd_pass_cut.c rd__clear_skip_readback`). A replay that covers it first forgets it; a new
texture or renderer holds none. The alphas differ from the chain's only where WORK2 kept the fill
(VD-30), and nothing reads them before they are written again.

## WORK2 under the lamps' area

Under the lamps plan the pass that draws the lamps into WORK2 loads, clears and stores only the
tiles of the lamps' screen boxes and of the region the last lamps frame lit
([RENDER_LAMPS.md](RENDER_LAMPS.md#the-lamps-glow-for-less), `port/render/rd_lamps.c`). What it
keeps across frames: WORK2's texture (id and size) and the texel rect a confirmed lamps pass may
have lit; every other texel of WORK2 holds (0, 0, 0, 0), the fill's colour, stored by that pass.
The rect is forgotten (the next lamps pass whole) at `rd_init`, at a new WORK2 texture or one
with its new-target clear pending, after a replay that writes WORK2 any other way than the lamps
plan's fill, mask and lamps or the dark plan's undrawn chain, at any other render pass on
WORK2's colour, under the replay tool's pass window, and when the planned pass does not begin
with the fill's clear to (0, 0, 0, 0) and a colour store. The dark plan's lazy clear of WORK2 is
(0, 0, 0, 0), so drawn or not it keeps the rule. Under the lamps and the whole plans WORK2_PAD's band
is a lazy clear of its colour (0, 0, 0, 192) as under the dark plan (the table above), and under the
dark plan, where no later command of the frame touches WORK0, WORK0's (0, 0, 0, A) a lazy clear
too instead of a clear at the chain's place.

## The work clear

`ICO_RD_WORK_CLEAR=RRGGBB` in the environment (the game), or `rd_replay_tool --work-clear RRGGBB`,
clears every live target's colour but SCENE, DISPLAY, DISPLAY_HELD, FEED128, FEED_HELD, WORK3_HELD and
the display layer's slots (COMPOSITE, COMPOSITE_HELD, PRE_DISPLAY, PRE_HELD, read across replays:
[DISPLAY_LAYER.md](DISPLAY_LAYER.md)) to that
colour with alpha 0x80 at the head of every replay, after `rd__clear_new_targets`
(`port/render/rd_upload.c` (`workClear`); `rd__set_work_clear` overrides the environment). A texel
the frame reads before drawing it then carries the colour downstream: in a target (`--target
NAME`), in a pass's picture (`--pass-dump DIR`), or on screen. The depth and stencil stay. It costs
one clear pass a target a frame, so it is a diagnostic only. One line at its first replay:

```
rd: work clear: every target but SCENE, DISPLAY and the feedback kept across frames (DISPLAY_HELD, FEED128, FEED_HELD, WORK3_HELD, the display layer's COMPOSITE, COMPOSITE_HELD, PRE_DISPLAY, PRE_HELD) cleared to FF00FF before every frame (ICO_RD_WORK_CLEAR, a diagnostic): 13 named (SHADOW0 SHADOW1 ... WORK2_PAD) and N temporaries; a texel a frame reads before drawing it shows that colour
```

A replay with the work clear against the same replay without it differs exactly where the frame
reads a texel it did not draw. ctest `rd_blur`'s `glow_edge_wide` case runs
the flare at 512, 848 and 2048 wide over magenta and green work buffers: SCENE is the same bytes
both ways with the strip, and differs in the left eighth of the frame without it.

## The ripples between ticks

The drained room's ripple rings (issue 106) are strips projected on the CPU through the frame camera
(`ico2/sugipon/src/puddle.c` (`drawRipple`); `gif_DrawStripFST`), and their STs into the puddle's
reflection block are their projected points scaled: S = (x - 2048) 0.9 / width + 1.5 and T = (y -
2048) 0.9 / height + 1.5 a pixel, with Q 1; the outer ring's STs come from a rotated spoke point, so
they are not a function of the ring's own position. Between ticks the presenter re-projects each
vertex through the blended camera ([RENDER.md](RENDER.md#camera-blending)) while the block's
reflection, drawn under its pushed camera, moves with that camera too. With the tick's STs kept, the
rings sampled the reflection where the tick had put them, about half a tick's motion off at the
half-tick presents, all rings at once.

`drawRipples` sets `gif_HostFrameProjectedSt(0.9 / width / 16, 0.9 / height / 16)` (the scale a 12.4
unit) around its strips; the decoder ends a batch when it changes and passes it to
`rd_frame_projected_st` at the flush, and `rd_screen_prims` records it in the frame-projected draw
(RDC_SCREEN `b[5]` `RD_SCREEN_ST_SHIFT`, `f[0]`, `f[1]`; `port/render/rd_core.c`). Where the
presenter re-projects such a draw's vertex, after `reprojStq`, it adds the vertex's own move from
the tick's X and Y times the scale to S / Q and T / Q (`port/render/rd_interp.c` (`reprojStShift`):
`s += dX f[0] q`, `t += dY f[1] q`), in the draws that are the tick's alone and in matched pairs
(dX from cur's X). The STs are only shifted, never made again from XY. Dumps from before it have
`b[5]` 0 and replay as they did. Measured on the v13782 dump (`--list`'s vertices read from the
file): dS/dX = 8.1758e-05 = 0.9 / 688 / 16 and dT/dY = 1.25555e-04 = 0.9 / 448 / 16, both
positive, the inner ring's vertices within one 12.4 unit of the formula, the outer ring's up to 208
off it.

`rd_replay_tool --list` shows ` st-shift (dsx,dsy)` on such a draw; `--interp` counts the
re-projected draws with their texture shifted, and the 10 s `interp:` summary's fourth line ends
with "N re-projected draws with their texture shifted (the ripples)". ctest `rd_interp_test`'s
`testRippleSt` (the vertices: S / Q and T / Q the tick's plus the move times the scale, the tick's
without the shift, a strip under a pushed camera unmarked) and `testRippleStPixels` (on a device:
every strip pixel samples a 256 x 256 gradient where it stands within one level half way through a
pan, more than two levels off without the shift) pin it.

## Screen sprites redrawn under a new key between ticks

A screen prim (RDC_SCREEN) of one tick only, with no match in the other tick, fades with t when its
blend fades with its vertex alpha (`alphaFades`: C = As, D = Cd, ABE on, PABE off), the tick's in
and the tick before's out ([RENDER.md](RENDER.md#interpolation-and-presentation),
`port/render/rd_interp.c` (`unmatchedPass`)). The load screen's black bars are the game's own
640-wide sprites, one pair per layout (`ico2/common/src/layout_texture.c`: grid lines 0 and 200,
640 x 70 and 640 x 60, texProperty 178/179 to 431/432 in layouts 17 to 64), keyed by the layout's row
(`LT_HOST_KEY(e, 0)`). When the screen changes layout, the old bars exist in the tick before only
and the new ones in the tick only: the same sprites under other keys. Cross-faded, two identical
opaque bars cover 1 - t(1 - t) of the picture beneath, 0.75 at t = 0.5, so a quarter of it
showed through for a present or two at each change of layout and before a save loaded, at any
frame rate but Original (issue 139).

Before the fade, `pairSame` pairs each fading screen prim of the tick only with one of the tick
before only that is the same draw: the same list, the same command but for its key and payload
offset, every vertex the same in every byte (X, Y, Z, STQ, RGBA) and the same state block at the
draw (`stateDiff` has nothing to emit either way: texture, blend and its FIX, tests, scissor). The
tick's is drawn whole and the tick before's is not drawn; each draw pairs once at most; a hash of
(list, command, vertices) over the tick before's candidates and one probe for each of the tick's
keeps it linear. Everything that does not pair fades as before, and a prim that does not fade (the
switch at t = 0.5) is not paired: it is already drawn whole on either side. No game code changes.

The 10 s `interp:` summary's third line counts them after the draws not placed: "N identical
screen prims paired across a layout change (drawn whole)" (`RdInterpStats.screenPaired`), and they
are not counted in its "faded in" and "faded out". ctest `rd_interp_test`'s `testBars`
(`port/render/test/rd_interp_bars_test.inc`) pins it: two ticks whose top and bottom bars carry
different keys and the same geometry draw the tick's bars once each at full alpha at t = 0.25 and
0.5 and the tick before's not at all, 2 pairs; with the tick's bars 4 pixels taller, or drawn with
another blend FIX, nothing pairs and both fade (0x40 each half way). `testUnmatched`'s fading
sprites differ in colour between the ticks, so they still cross-fade.

## The crack fill after lists 4-6

The crack filler is described in [RENDER_POST.md](RENDER_POST.md#crack-filling-above-1x). SCENE's own fog
arms it (`rd__crack_fill` from `doFog`; in a picture without fog the walk itself at the start of list 7,
`rd_crack_nofog.c`, [Without fog](RENDER_POST.md#without-fog)) and the walk draws it from the start of list 7 on, the
same replay only, where `rd__crack_fill_place` puts it (`rd__crack_fill_at` before each command of
the list loop in `port/render/rd_replay.c`: after the glow's `cleanUpFB` with RGB alone, or as the
first draw of the aura's paste pass, else before the first command that may read or write SCENE;
[RENDER_POST.md](RENDER_POST.md#the-fills-place-after-list-7)): the snapshot of SCENE's colour
(`rd__replay_take_snap`) ends the pass open there,
SCENE's depth goes to `RHI_STATE_DEPTH_READ` and is sampled where it is, and the fill's own pass
binds SCENE's colour alone, loaded and stored (`fillWork`); the next pass that binds the depth
takes it back to DEPTH_WRITE. So nothing breaks the scene pass at the fog: on the fog's local read
(`RD_FOG_LOCAL`: a tile-based GPU, and desktop Vulkan where its probe kept the local reads,
[below](#the-desktops-local-read-and-its-probe)) the fog and lists 4-6 draw in the scene pass the
draws before them opened (and the glow's `cleanUpFB` after them), and the pass ends where the
glow's, the depth of field's or the aura's passes end it anyway; in the aura's rooms the fill is
drawn in the paste's pass, no pass of its own; on the other paths the fog's own pass and lists 4-6's are as without
the fill. Against the fill before the fog (which ended the scene pass for copies of SCENE's colour
and depth and began it again with both loaded, then dropped the depth's store at its end): one copy
fewer (the depth's, 8 bytes a texel), the store and load of colour and depth at the break gone, the
fill's pass on the colour alone, and SCENE's depth stored at the scene pass's end for the fill's
read (the store plan's `PlanDepth.late`, [below](#the-store-plan)): about 40 to 60 MB a replay less
at 2366 x 1080. The fill's GPU time, the colour's copy and its pass, is the picture effect `crack
fill` (`RD_PERF_POST_CRACK`): the 10 s `effects:` line, the perf CSV's `gpu_crack_fill_ms` and the
tool's `gpu:` line. The picture differs from the fill before the fog at the cracks only (the bound:
[RENDER_POST.md](RENDER_POST.md#crack-filling-above-1x), [DIVERGENCES.md](DIVERGENCES.md) VD-20). Tests:
`rd_crack_tiler`, `rd_crack_tiler_on`, `rd_crack_tiler_fold`, `rd_crack_tiler_fold_mali` (the
local read: one pass more than without the filler, the fill's own; SCENE equal to the depth copy
path's byte for byte), `rd_crack_glow` and `rd_crack_aura` (the place: SCENE the bytes of the fill
at the start of list 7, two and one passes fewer), `rd_crack_late_ab`, `rd_glow_cheap_ab`
([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

At a reach of 1 texel on both axes (2x on a whole scale) the fill draws `crack_fill1_ps`
(`CRACK_REACH_1`, selected in `rd_crack_fill.c`): the four neighbours are read first and a texel
with no pair of them in front of it along an axis is left at once. A run of one texel has the
immediate neighbours for its ends, so the decision is the general one's with `l = r = u = d = 1`
and the bytes are the same; 5 depth loads a texel against 13 for `crack_fill_ps`, and a texel with
no pair in front (every plain surface texel) reads nothing more. The general shader keeps the full
loop: a texel with no neighbour in front at distance 1 can still be a crack of 2 or 3 texels, so
the early exit does not hold at a reach above 1. `rd_crack_test` replays the frame with
`rd__crack_fill_force_general` and compares every byte of colour and depth.

### The crack fill's scratch depth

`port/render/rd_fill11.c` ([RENDER_POST.md](RENDER_POST.md#the-crack-fill-in-list-11s-pass)): where the
crack fill's draw is held to list 11's first pass on SCENE, that pass binds SCENE's colour and, in
place of SCENE's depth (which the fill samples, and which `rhi.h` forbids sampling while it is
bound read-only), the **scratch depth**: one D32F_S8 texture of SCENE's texture size
(`RHI_TEX_DEPTH_STENCIL` alone, "rd fill11 depth"), loaded and stored DONT_CARE in depth and stencil
on every use, so its contents are never read and nothing moves to or from memory for it on a
tile-based GPU (the attachment bytes counted, `rhi_traffic.c`: none). Made at the first held fill
(logged once, `rd: crack fill: with list 11: the scratch depth made (WxH, D32F_S8, X MB; never loaded
or stored)`: 12.2 MB at 2366 x 1080, its memory held from then on; the RHI has no lazily allocated
memory to put it in) and made again at another size of SCENE; destroyed and its handle forgotten at
`rd_shutdown` (`rd__fill11_shutdown`, through `rd__crack_fill_shutdown`), so a later renderer never
binds an earlier device's handle. List 11's draws in that pass neither test nor write the depth, the
fill's depth twin neither (Z ALWAYS, no Z write); a draw that would is drawn in a pass with SCENE's
own depth. Off on the Arm, Qualcomm and Apple classes, where the texture is never made.

## The desktop's local read and its probe

The three local-read paths (the fog's depth read inside the scene pass, `fogLocal`; DATE through
the stencil bit, `dateStencil`; the motion blur's and the other post sprites' destination read,
`fxDstLocal`; [RENDER.md](RENDER.md#the-device-profile)) draw the same bytes as the snapshot paths:
their self-tests check it on the device at start (`rd_date_selftest.c`, `rd_fog_path.c`,
`rd_fx_plan.c`); the A/B of `docs/port/evidence/perf/x2-ab.sh` (lavapipe, the desktop class, the
fog's and DATE's paths forced by their `[dev]` keys) found every target of three dumps at 1x and 2x
identical but the DATE snapshot, which the stencil path does not make; and `rd_blur_test`'s case l
draws the motion blur through the local read on lavapipe with every target equal to the CPU model.
On an immediate-mode GPU they save, a picture: the three R8 DATE snapshot
passes and their pass breaks, the fog's two depth transitions and two pass breaks, the motion
blur's copy of SCENE (4.9 MB at 2x), and keep the fog and lists 4-6 in the scene pass. What they may
cost there: SCENE's colour and depth are made with the input-attachment usage and sit in the
local-read layout (`VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR`, `port/rhi/vk/vk_cmd.c`
(`rhi_cmd_begin_render_pass`)) for the whole scene pass, which a driver may answer by giving up the
colour and depth compression of lists 0-2. Which is larger on a given GPU is not known, so the
desktop class decides it on the device.

**The default.** `rd__profile_init` (`port/render/rd_profile.c`) turns `fogLocal`, `dateStencil`
and `fxDstLocal` on for the desktop Vulkan class (not a tile-based GPU, not MoltenVK) where the
device has local read (`RhiLimits.localRead`: `VK_KHR_dynamic_rendering_local_read`, or Vulkan
1.4's feature) and `rd_init` was given a window (`g_rd.windowed`: the game). D3D12, D3D11 and
OpenGL have no local read and keep the snapshots. A headless run (the replay tool, the tests) keeps
the snapshots unless `ICO_RD_LOCAL_PROBE` is set: `1` the game's default and its probe (where the
self-tests run: `rd_fog_selftest`), `0` the local reads without the probe. The `[dev]` keys
`fog_path`, `date_path` and `fx_dst_local` still set each flag; one of them set leaves the probe
out (`desktop local read on ([dev])` or `off ([dev])`).

**The probe** (`port/render/rd_local_probe.c` (`rd__local_probe`)), once a renderer, after the
first run of the self-tests (`rd_fog_selftest`: DATE's, the fx local read's, the fog's), where
the flags they left on include one of the three. A frame of its own, never recorded or presented,
on SCENE at its real size and scale: list 0 clears SCENE and draws 8 full-frame layers of 16 x 16
untextured sprites, each layer nearer than the last (Z test GEQUAL, Z written), half the cells
with alpha 0x80; list 3 three full-frame DATE sprites (DATM 1, 0, 1); list 4 the fog (`RD_POST_FOG`
with a table, as `ZFog.c` records it); list 7 the motion blur's sprite (ALPHA LERP FIX 0x20 over
the whole frame). One untimed replay first (the pipelines made, the GPU awake), then blocks of two
replays with the local reads (the flags and the fog's path as the self-tests left them) and two
through the snapshots (the three flags off, the fog through the path the desktop order tries first,
in place where the depth is sampled), SCENE's textures made again before each block
(`rd__scene_textures_remake`: the input-attachment usage follows the flags), a second round only
while the first took under 20 ms of the CPU's clock. MSAA is held off (the local reads never draw
inside the MSAA epoch); the fog's own probes do not take these replays (`rd__fog_timing`), and the
fog draws as in a game frame (the crack fill after lists 4-6 above 1x under Enhanced). Each replay's GPU
time is its record's (`RdPerfRecord.gpuMs`, the first timestamp to the last list's), read once two
more replays (a clear of SCENE: `RHI_FRAMES_IN_FLIGHT`) have brought the stamps in
(`rd__perf_gpu_ms_of`); the least of each way counts.

**The verdict** (`rd__local_probe_keep`): the local reads stay unless their least time is more than
5 % (`RD_LOCAL_PROBE_TOLERANCE`) above the snapshots'. Off: the three flags go off, each with
`rd: profile: <flag> off (probe)` and `(probe)` after it in the profile's words
(`rd__profile_probe_off`), every named target is made again without the usages
(`rd__targets_remake`), and the fog's self-test runs again in the desktop order (in place first),
so the depth path in force is one that passed. Without GPU timestamps (or with `[dev]
perf_list_stamps = false`) the probe does not run and the local reads stay. The line:

```
rd: profile: local read on the desktop: kept (probe 0.412 vs 0.530 ms): the local reads vs the snapshots, the least of 4 and 4 replays of its frame on SCENE 688x448 at 1376x896 texels; kept unless more than 5 % slower; 9.8 ms
rd: profile: local read on the desktop: off (probe: slower, 0.611 vs 0.530 ms): ...
rd: profile: local read on the desktop: kept (not probed: no GPU timestamps)
```

and the profile's start line and the `ico_pc: summary:` line end with the desktop's words
(`; desktop local read on (the probe follows the self-tests)` at start, `, desktop local read kept
(probe 0.412 vs 0.530 ms)` in the summary; `off (no window: ...)` in a headless run). The numbers
are the probe frame's, not a game picture's: they say which way is cheaper on that GPU, not by how
much a picture gains. The snapshot pipelines the start-up set left out (it was gathered with the
local reads on) are made at the probe's first snapshot replay; the probe's wall time in the line
includes them.

**Tests.** `rd_local_probe_rule` (`rd_local_probe_test`: the verdict on synthetic times, no
device); `rd_local_probe_kept` and `rd_local_probe_off` (lavapipe through `rd_fog_selftest_test`
with `ICO_RD_LOCAL_PROBE=1`, the local reads' time counted a quarter or four times by
`ICO_RD_LOCAL_PROBE_SABOTAGE=fast|slow`: kept, the fog's path local at both scene sizes; off,
`DATE stencil off (probe)` and the fog in place at both sizes). The real cost on an immediate-mode
GPU is measured by the probe line of a reporter's log; no hardware number exists before it.

## The shadow count in one draw

The shadow commands need the count target and the depth target of one texel size
(`port/render/rd_replay.c` (`shadowTargets`), `port/render/rd_msaa_shadow.c`
(`rd__shadow_size_agree`)). A temporary of the scene's GS size made at another scale (a frame
recorded before the targets were made again at a scale change, replayed after it) is made again
at the scale in force (`shadow count: the count target made at WxH texels before the scale
changed is made again at the scene's WxH ...`); any other mismatch skips the command with both
sizes in the line (`shadow count: the count target is WxH texels (GS ...), its depth target ...:
the shadow command skipped`, the first 8, then every 100th).

Under MSAA the count is drawn on the multisampled scene's own depth and stencil instead, by the
seven draws at the epoch's sample count, and the count target is that colour's resolve (each
pixel the mean of its samples; the one draw cannot read a multisampled stencil):
[MSAA.md](MSAA.md#the-shadow-count-in-the-epoch). Without MSAA, and under MSAA where that way
does not apply, the following holds.

The shadow volumes count on the stencil of SCENE's depth, bits 0-5 holding n mod 64 for n the net
count of faces in front of the scene ([RENDER_POST.md](RENDER_POST.md#shadows)). The resolve
(`RDC_SHADOW_RESOLVE`, `port/render/rd_replay.c` (`doShadowResolve`)) turned that into the colour
the GS sum leaves in FBP 0x142 with seven full-frame draws on the count target at the scene's
scale, its colour cleared to 0 at the pass's load: draw k (0..5) `blit_ps` with colour 4 << k,
blend ONE + ONE, RGB written, the stencil test EQUAL to 1 << k under read mask 1 << k; draw 6 colour
A = 0x80, A written, the stencil test NOTEQUAL 0 under read mask 0x3F (`rd__shadow_resolve_key`,
`port/render/rd_pipeline.c` (`shadowStencil`)). With m = stencil & 0x3F the count target's texel
is therefore

    R = G = B = 4 m (0..252, the sum of 4 << k over the bits set; never saturating)
    A = 0x80 where m != 0, else 0

Above 1x `shadowReduce` then box-averages the scaled count into `s_shadowRed` at its GS size
(`box_reduce_ps`), which `resolveTexture` hands to the first blur level (the only reader of the
count: the next command reads it as SHADOW0's texture). That average is float arithmetic, not
integer: for output pixel p, lo = floor(p) * f - (ox, 0) and hi = lo + f (f = `DrawCB.param.xy`,
the source texels per pixel, `tc->sx` on x with Full pixel's left-out texels ox in
`DrawCB.scale.z`), the texels [max(floor(lo), 0), min(ceil(hi), size)) visited rows outer and
columns inner, each added as `sum += Load(x, y) * (wx * wy)` with wy = min(hi.y, y + 1) - max(lo.y,
y) and wx likewise, and the pixel `sum / (f.x * f.y)`, stored by the RGBA8 target's float to UNORM
conversion. At scale 2 every weight is 1 and the mean of four multiples of 4 (or of 0 and 0x80) is
a whole number, but at 4x a mean of 16 texels can fall on a half (two texels of 4 among 16 zeros),
so an integer rewrite would not round as the float sum does.

`shadowCountOne` (`RdProfile.shadowOne`; the draw in `port/render/rd_shadow_one.c` (`rd__shadow_one_draw`)) does both in one draw at the GS size: `shadow_count_ps`
(`port/shaders/blit.hlsl`, behind `blit_vs`) loads the stencil of each texel of the pixel's box
through the depth's stencil view (`RHI_ASPECT_STENCIL`, the depth in DEPTH_READ, the channel
`RhiLimits.stencilViewChannel` in `DrawCB.mode.x`), masks it to m and loads the texel m of a 64 x 1
RGBA8_UNORM table holding the bytes above (`rd__shadow_table_texel`, uploaded once). Reading the
table with `Load` gives each term the float the seven draws' count gives `box_reduce_ps` (an
RGBA8_UNORM texel's conversion does not depend on which texture holds it), and the loop is
`box_reduce_ps`'s, the same expressions in the same order over the same `DrawCB` (each term it adds
is `box_reduce_ps`'s term, in its order; the terms of m = 0, exact zeros, are left out: "The pass
and its reads" below); at scale 1
(f = 1) a pixel is its one table texel (v * 1 / 1 = v). So the bytes the levels read are the seven
draws' and the reduction's. At scale 1 it writes the count target itself; above 1x it writes
`s_shadowRed` and leaves the scaled count target undrawn (a per-frame temporary target nothing else
reads). A reset that no volume pass took is recorded first as its stencil clear (`endPass`), so a
frame without volumes reads zeros. Under MSAA the count's pass has already closed the epoch
([MSAA.md](MSAA.md#where-the-epoch-closes)): the stencil is SCENE's single-sampled one, so the one
draw covers every anti-aliasing setting.

**Where the seven draws stay.** A backend without the view (`RhiLimits.stencilView` false, or a
depth-stencil that cannot be sampled, `depthSampled`), `[dev] shadow_one = false`
(`ICO_RD_SHADOW_ONE=0`, the A/B), and a device whose self-test finds the one draw wrong. The
view is optional: a backend that cannot make it for a texture (Vulkan, OpenGL or Direct3D 11; a
MoltenVK stencil-aspect view or an old GL texture-view driver may refuse) keeps the texture with its
depth, logs `texture NAME: the stencil view was not made: no stencil views on this device from now
(the shadow count takes the seven draws)` once (Direct3D 11's line has no texture name) and turns
`RhiLimits.stencilView` off. OpenGL and OpenGL ES first probe the view on a 1x1 depth-stencil at the
start, each step's error read apart: a refusing driver logs `rhi_gl: stencil view: off: <the step>
refused with GL error 0x....; the shadow count takes the seven stencil-tested draws (the same
picture)` and no texture asks for it (an Adreno 640 raised GL_INVALID_OPERATION at the SCENE
texture's view); OpenGL ES logs `rhi_gl: stencil view: on (...)` where it is made; the next one-draw resolve then turns `shadowOne` off for good, `[dev]`
or not (`profile: shadow count one draw off (self-test)`), and the stencil aspect is never bound
(Vulkan would otherwise sample the all-aspects view of a depth-stencil image). The self-test reports
`not run (the backend could not make a stencil view)`. Direct3D 12 has the view off
(`stencilView = false`, as `uintView`: never run on a Windows machine, and the self-test catches
wrong bytes, not a removed device) until a Windows run of the shadow self-test there; it keeps the
seven draws. The
start-up set holds the seven draws' and the reduction's pipelines as before and the one draw's
where the profile has it. The profile's start line and the summary say which: `shadow count one
draw`, `shadow count seven draws`, with ` ([dev])` or ` (self-test)` after it when that decided;
`rd_replay_tool --stats` prints `shadow count: N in one draw, M in seven draws` for the replay
(`RdPerfRecord.shadowOne`, `shadowSeven`).

**The self-test** (`port/render/rd_shadow_selftest.c`, run with DATE's on the fog self-test's first
run and again when SCENE is made at a new size): a frame of its own on SCENE (its colour as the
count target) counts 71 bands, band k at k in the top half and -k in the bottom half, the edges a
sub-pixel off the pixel grid, resolves it through both paths and compares the count at its GS size
byte for byte, with every band centre against the table (read inside the frame's exact width,
`rd__frame_wexact`: on a cropped frame, 624 wide at 16:10 with 614.40 exact, the last band's centre
fell in the left-out columns and turned a correct one draw off; a band with no column inside is not
read). The one draw is replayed twice, its
stencil read by gathers and then by loads; the gathers stay where their count is the seven draws',
else the loads where theirs is (the result is then the loads'), else the seven draws:

    rd: shadow count: one draw (self-test: equal to the seven draws over 688x448, 142 band centres ok) on SCENE 688x448 at 1376x896 texels, step 4
    rd: shadow count: the stencil read four texels a gather, equal to the seven draws byte for byte
    rd: shadow count: the stencil read a texel a load, as the gathers' count differs at 17 of 308224 texels, the first (40,300)
    rd: shadow count: seven draws (self-test: one draw differs at 17 of 308224 texels, the first (40,300): 00040480 for 04040480) on SCENE 688x448 at 1376x896 texels, step 4

A difference turns `shadowOne` off (`(self-test)`); `[dev] shadow_one = true` keeps it ("kept by
[dev] shadow_one"); `ICO_RD_SHADOW_SABOTAGE=1` makes the table wrong at m = 1 so the failure path
runs (ctest `rd_shadow_selftest_sabotage`). The self-test resolves under the running disc's step
(below).

**The pass and its reads.** The one draw's pass has one attachment, its destination at the
GS size (848 x 448 on the phone, 1.4 MB), DONT_CARE at the load (every texel is written) and
stored; no depth attachment: SCENE's depth is in DEPTH_READ and its stencil is a sampled texture
(the view), so a tile-based GPU loads and stores nothing of the 2364 x 1080 depth for it. Per
output pixel the box covers ceil(hi) - floor(lo) texels an axis, about f + 1 (3 or 4 at the
phone's 2.788 x 2.411: about 12.9 texels a pixel, 4.9 M stencil reads a picture, each of the
2.55 M stencil texels read about twice). The loop reads fewer of its table, the same sum:

- a texel whose m is 0 adds nothing: the table's texel 0 is 0 0 0 0 for both steps
  (`rd__shadow_table_texel`), so its term is +0.0, and sum + 0.0 is sum whether the driver fuses
  the multiply and add or not (sum starts at +0.0, every term is a product of non-negative
  values, so it never holds -0.0). Neither the table texel nor the column weight is computed for
  it;
- the table texel of a run of equal m is read once and held (`held`): the same texel of a
  texture nothing writes during the pass, so the same float4.

So every term that is added is the term `box_reduce_ps` adds, in its order, and the bytes are
unchanged; the reads per pixel go from about 26 (a stencil texel and its dependent table texel
each) to about 13 stencil reads and one table read per run of a non-zero m (none outside the
shadows). The self-test's sabotage (m = 1) still shows: a non-zero m is always read from the table.

The stencil is read four texels a gather (`shadow_count_gather`, `DrawCB.mode.y` 0): one
`GatherRed` (or `GatherGreen`, the view's channel) at the corner the 2x2 texels (x, y) to (x + 1,
y + 1) share, half a texel from any other footprint, so the four texels whatever the coordinate's
rounding (the sampler nearest and clamped; a texel past the stencil's edge is never used: the box
stops at it), as `font.hlsl`'s `sheet_cov4`. Two rows' m are gathered into registers (at most
`SHADOW_GATHER_SPAN`, 8, a row: the box is 4 texels at 2.8125x and 6 at the phone's 4.62x; a wider
box, above about 7x, takes the loads), then row y's terms are added left to right and then row y +
1's: the texels, the terms and their order are the loads', so the bytes are. At the phone's 2.788 x
2.411 that is about 4 gathers a pixel for about 13 loads (a box of 3 or 4 texels an axis: two
rows a gather, two columns a gather). A driver whose gathers of a stencil view are wrong is caught
by the self-test (below): its one draw then reads a texel a load (`g_rd.shadowLoad`,
`DrawCB.mode.y` 1), and the seven draws stay only where the loads are wrong too. Where the loads
are read, the draw binds `shadow_count_load_ps` (the entry built with `SHADOW_COUNT_LOAD`: the
loads alone, no gather in the module; `rd__shadow_count_loads`). A backend whose stencil view
takes no gather (`RhiLimits.stencilGather` false: Direct3D, whose `X32_TYPELESS_G8X24_UINT` has no
shader-gather support; the D3D11 debug layer stops a draw whose pixel shader merely holds such a
gather, error 416, on the WARP run of `rd_msaa`) always reads a texel a load, and its
self-test skips the gathers' replay:

    rd: shadow count: the stencil read a texel a load, as the backend's stencil view takes no gather `rd_replay_tool
--stats` ends the one draw's clause with `four texels a gather` or `a texel a load`
(`RdPerfRecord.shadowGathered`).

The pass list names it `shadow count 848x448` (`RD_PERF_ID_SHADOW_COUNT`: the label `shadow`, the
target `count`, [RENDER.md](RENDER.md); not the count target's `list 3 temporary`); the seven
draws' reduction above 1x is named the same. `rd_replay_tool --stats` prints, after the counts:

    shadow count: 1 in one draw, 0 in seven draws (profile one draw); the one draw's pass: colour 848x448 not loaded, stored (1.4 MB), no depth attachment; the stencil read as a texture, 2364x1080 (2.4 MB), four texels a gather; the count target's colour neither loaded nor stored in 1 passes (2364x1080, 9.7 MB each way)

(`RdPerfRecord.shadowOneW`, `shadowOneH`, `shadowReadW`, `shadowReadH`, `shadowColorDropped`,
`shadowColorW`, `shadowColorH`).

**Where the phone's 3.2 ms goes (not measured).** The PowerVR phone's log (stage 6, Resolution
Auto) has the
pass at 2.7-3.2 ms in every 10 s block while the scene pass after it (`list 3 SCENE`, the
composites) is 2.5-3.1 ms; lavapipe's replay of the frame has it at 16.0 ms against 1.3 ms for
SHADOW0's one draw of a quarter of the texels. Two parts, neither isolated on the device: the
shader's reads (above: about 26 a pixel without the two cuts, a dependent pair each), and the tile
work a tile-based GPU attributes to the next timed pass ("the last scene pass carries the earlier
passes' tile work"): the volumes' pass before it loads and stores the count target's 2364 x 1080
colour (9.7 MB each way, nothing read: next section) and SCENE's depth and stencil, and its stores
end inside the count pass's stamps. Both cuts are byte-identical; their share of the 3.2 ms is for
the phone's next log to say.

## The count from the stencil

Above 1x the shadow's first fine level (`port/render/rd_shadowres.c`, [RENDER_POST.md](RENDER_POST.md#the-shadows-levels-above-1x))
reads the count at the scene's texels, drawn there in a pass of its own after the one draw
(`port/render/rd_shadow_one.c` (`fullPass`): `shadow_count_ps` at a box of one texel over the
count target, 1728x1344 on issue 123's tablet at 3x, where the reporter's log had it at up to
10.69 ms and list 3 at 8.6-14.4 ms, against 3.4-4.1 ms before the levels were drawn at the scene's
scale). The count reaches the step in one of three forms (`port/render/rd_shadow_count.h`), each
the same bytes:

- **the stencil step** (`shadowres_step_stencil_ps`: `shadowres_step_ps` built with
  `SHADOWRES_FROM_STENCIL`): no pass. Inside its box the full-size pass writes at texel (x, y)
  `table[m] * (1 * 1) / (1 * 1)`, m the stencil's bits 0-5 there (`+0.0` plus one product, divided
  by 1: the table texel's float), and 0 outside it (its clear); stored to RGBA8 that is the table
  texel's bytes, and the step loads it as an RGBA8_UNORM texel of those bytes as it would load the
  table's. So the stencil build loads, where the step loads a count texel, the table texel of the
  stencil there (0 outside the pass's texel box, `DrawCB.aux0`; the view's channel in
  `DrawCB.mode.w`), and every other operation of the step is the same text. Its group is a layout of
  its own: t1 the stencil view, s1, t2 the table, t3 the empty-area mask (the reduced count);
- **the full-size pass** (`fullPass`);
- **the seven draws** (`rd_replay.c` (`doShadowResolve`) when the one draw declines: the seven
  stencil-tested draws at the full size, then `box_reduce_ps` to the GS size): the full-size count
  is the table's bytes by construction, and the GS-size count is the one draw's by the shadow
  count's self-test (`rd_shadow_selftest.c`). Measured on lavapipe before this release:
  `fx-adreno` at the tablet's 3x with `ICO_RD_SHADOW_ONE=0` against the one draw and the full-size
  pass, every PNG the same bytes, 50 passes either way and 6 draws more.

**The guard.** The stencil step stands while the depth-stencil and the count target are as the
one draw left them. So at the count the pass is kept ready (its pipeline, group, `DrawCB` and box)
and both textures are watched: `rd__transition` (`port/render/rd_replay.c`) calls
`rd__shadow_count_touch` first for every texture it is asked about, and a touch of either before
the first level's step draws the pass right then, in the replay's list, before the touch's barrier
(the depth still in DEPTH_READ, its stencil the count's), the line `rd: shadow count: the
full-size pass drawn after all: the depth was touched before the level's step (replay R; reported
once a reason)` (or the count target; `the depth's texels are not the count's` where their sizes
differ, `the stencil step's shader or pipeline could not be made`). Every write of either goes
through a transition first (a pass's attachment, a copy's destination, a clear's pass), and a
sampled read is caught too. The game's commands between the count and the first level sprite are
state commands and the SHADOW0 target (`3:30`-`3:39` on the fixtures), so on the game's frames the
watch sees nothing. The step takes the count (`rd__shadow_count_take`) and the watch ends; the
walk's end (`rd__store_plan_end`) ends it too with the pass never drawn: above 1x nothing reads
the scaled count target's colour after the count but the step ([The shadow count's
colour](#the-shadow-counts-colour)). A touch in another command list than the replay's cannot put
the pass before it: that chain is refused (the PS2's size, `the depth or the count touched in
another command list`), which the replay's own transitions never give. After the step the watch
goes on without a pass: a second first-level step of the same chain reads the stencil again where
nothing touched it since, and is refused (the PS2's size, `a second first-level step of the chain
after the depth or the count was touched`) where something did. A count into SCENE (the
self-tests' frames) keeps the full-size pass.

**The check.** Until it passed every count above 1x takes the full-size pass. The first presented
replay with a count above 1x (a self-test's own frame is never presented, nor is `rd_replay_tool
--pass-dump`) draws its picture that way and, besides, the first level again from the stencil
and from the seven draws' full-size count, into scratch textures, over the same box with the same
mask (`rd_shadowres.c` (`checkDraw`)); the three levels go into one readback buffer in that
replay's list and are compared byte for byte when its frame slot is recycled, after the slot's own
fence wait (`rd__shadow_count_collect`, from `rd_perf.c`): no wait of its own. At the tablet's 3x
SHADOW0's level is 864x768, so about 8 MB is read back once (the rows aligned to the device's copy
pitch), with 2 x 2.6 MB of scratch levels and the 1728x1344 seven-draw count (8.9 MB) made for that
replay and freed at the compare. The check replay's GPU cost over its picture: a level step from
the stencil, the seven draws at the full size, a level step from them and three copies (a guess of
5-15 ms on the tablet, once a run). The stencil step differing keeps the full-size pass for the
run: `rd: shadow count: the check at the first shadowed scene: the first level from the stencil
differs from the full-size pass's at N of M texels of WxH, the first (X,Y): ... ; above 1x the
full-size pass for this run`, the ledger's row refused. The seven draws differing leave them out
of the trial. Passed: `rd: shadow count: the check at the first shadowed scene: the first level
from the stencil equal to the full-size pass's at all M texels of WxH; the seven draws' equal too (K
KB read back at its slot's recycle, no wait); the forms timed next`. A check replay whose depth was
touched before its step tries again at the next presented replay (8 such refuse the stencil step
for the run); one with no first level step (a window without volumes) tries again uncounted.
`ICO_RD_SHADOW_COUNT_SABOTAGE=1` makes the step from the stencil read an empty box, so the check
refuses it (`rd_shadow_count_check_sabotage`).

**The choice.** After the check, each device times the forms at the same scene: the presented
replays the perf lines time pass by pass (one every 250 ms) take the stencil step, the seven draws
and the full-size pass in turn, 3 each, and each one's list 3 GPU time (the sum of its pieces
begun in list 3; a piece without its two stamps leaves the sample out and is counted) is that
form's sample. The replays between take the stencil step. The stencil step is kept unless another
form's median is lower than its own by more than the margin: the larger of 10 % of the stencil
step's median and the widest spread (max - min) of any form's samples (`rd_sc_choose`). The forms
differ by a whole pass (the full-size pass at 3.6-11.4 ms in the issue 123 log), while list 3's
own spread over a scene is what the samples measure; a difference inside that spread never flips
the choice, so two runs on one device do not alternate on a marginal one. The line `rd: shadow
count: above 1x the stencil step, timed at the first shadowed scene (list 3 a replay, the median of
3 timed replays each, taken in turn): the stencil step 4.12 ms, the full-size pass 9.80 ms, the
seven draws 7.33 ms; another form only below the stencil step's by more than 0.62 ms (the larger of
10 % of it and the samples' widest spread) (replay 412; 0 timed replays' stamps unwritten; the same
bytes in each form)`. Without GPU timestamps (or pass timing: iOS) `rd: shadow count: above 1x the
stencil step, untimed: no GPU timestamps on this device`; a trial that cannot finish in 36 timed
replays keeps the stencil step untimed, said. A player sees nothing of the check or the trial (the
same bytes); their cost is the full-size pass's, as in every picture of the release before, on the
replays before the check passes and on 3 full-size and 3 seven-draw replays of the trial. At the
start `rd: shadow count: above 1x the full-size pass until the check at the first shadowed scene
... passes; then the device times ...`, or the seven draws' line where the device has no stencil
view. No config key; `ICO_RD_SHADOW_COUNT_FORM`, `ICO_RD_SHADOW_COUNT_TOUCH` and
`ICO_RD_SHADOW_COUNT_SABOTAGE` are the tests' ([TESTING.md](TESTING.md)).

**Where it applies.** Above 1x on any axis up to the levels' cap (non-uniform scales and Full pixel
alike: the step reads the count's own texel grid, the depth's of the same size). At 1x the one
draw writes the count target itself and nothing here runs; above the cap the levels keep the PS2's
sizes and no full-size count is read. Under MSAA, inside the epoch the count is the seven draws on
the multisampled stencil and its covered-majority resolve (no form); where the epoch closed before
the count, the one draw reads SCENE's single-sampled stencil and the forms apply.

**Counts.** `RdPerfRecord.shadowCountStencil`, `shadowCountFull`, `shadowCountSeven`,
`shadowCountGuard`, `shadowCountForm`; the 10 s shadow clause ends `...; the count 412 from the
stencil, 0 full-size passes, 0 seven draws, 0 guard fallbacks, form stencil)`; `rd_replay_tool
--stats` `stats: shadow count above 1x: 1 from the stencil, 0 full-size passes, 0 seven draws, 0
guard fallbacks (form stencil)`; the attempt ledger's row `the shadow levels' count from the
stencil` (steps from the stencil, full-size passes drawn after all; refused with the form the
device timed cheaper). `rd_replay_tool --fine-check` draws the full-size pass after a step from
the stencil too, so the check reads back the count the step stood for (the stencil-to-table
equality). Tests: `rd_shadow_fine_ab` check 9 and `rd_shadow_fine_ab_gl` (each form RAN and gave
the full-size pass's bytes; the guard), `rd_shadow_count_check` and
`rd_shadow_count_check_sabotage` (the check passed, and a wrong step refused), `rd_shadow_fine`
(the trial's order, median, the choice by table, the check's comparison, words).

## The shadow levels' tent: the empty skip and two passes

Above 1x each fine level takes the tent its magnification supplied after the three steps
(`port/render/rd_shadowres.c`, [RENDER_POST.md](RENDER_POST.md#the-shadows-levels-above-1x)), in
one pass (`shadowres_tent2_ps`) that sums 2 L - 1 by 2 L - 1 texels at every texel of the level (5
x 5 at L = 3). On the owner's Pixel (PowerVR D-Series, the opening's lamp scenes at 2.8125 x
2.41, SHADOW0 1272x768) the level 0 tent is about 2.3 ms of a shadowed picture and its step about
2.6 ms, the two the largest passes of list 3; the volumes' box there is the whole picture, so the
box cuts nothing (the 10 s clause: render areas of 99.9 % of the targets). The step's empty-area
test makes a texel whose count is 0 cost 9 loads against about 77 for one that is not, so the
step's time puts the nonzero share of level 0 near 30 % (an inference from the tent's time a
load, not a measurement). Two other forms of the tent give the one pass's bytes, and the rc
bench priced both on that phone with its picture check
([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate); the bench of
2026-11-30, 886 pictures compared, 0 differing): **two passes are the default** on every backend
and device, the empty skip stays off.

| form | the three frames with large levels (baselines 19.50, 21.33, 15.65 ms) | the five others |
|---|---|---|
| two passes | -2.24, -2.29, -2.17 ms | within 0.2 ms |
| the empty skip | +0.88, +1.13, +0.89 ms | +0.07 to +0.20 ms |

So the one pass's cost was its arithmetic, 25 whole-number taps a texel, not its fetches; and on
this tiler the empty skip's three passes cost more than the texels they skip.

- **The empty skip** (off; the tests' `ICO_RD_SHADOW_FINE_SKIP=1` with
  `ICO_RD_SHADOW_FINE_TENT=1`: it applies to the one pass alone; not among the bench's
  candidates, priced above). Before each level's tent a pass draws the level's mask
  (`shadowres_mask_ps`): a texel a cell of 8 x 8 level texels (`RD_SR_SKIP_CELL`), 1 where any
  byte of the cell is nonzero (a byte b loads as b / 255, 0 for b = 0 alone). The tent
  (`shadowres_tent2_skip_ps`: `shadowres_tent2_ps` built with `SHADOWRES_TENT_SKIP`) first reads
  the cells its texels lie in, the ends of its rows and columns held to the level's edge as the
  sum holds them (at most 2 x 2 cells: 5 texels over cells of 8), and returns 0 where all are 0,
  which is the sum's own value there: every byte it adds is 0 and (2 x 0 + W) / (2 W) is 0 in
  integers. Elsewhere the same text runs. Under the volumes' box the mask is drawn over the cells
  the step's box touches (the level is 0 outside that box) and cleared outside them. Its cost: a
  pass more a level, the mask pass reading each level texel once, and 4 loads at a texel the tent
  skips where it summed 25. The mask pass is timed with the tent (the 10 s split line's `tent`).
  `ICO_RD_SHADOW_FINE_SKIP_SABOTAGE=1` clears every mask instead (every tent with the skip then
  returns 0: the shadow gone), for the A/B to see.
- **The tent in two passes** (the default; the tests' `ICO_RD_SHADOW_FINE_TENT=1` draws the
  one pass, the bench's candidate "the shadow levels' tent in one pass"): the across and down passes (`shadowres_tent_ps`) the chain drawn
  whole takes, the one pass's bytes (the one pass is the two in integers), each over its box: across
  over the final box's columns and the step box's rows (every texel it sums is 0 outside them, the
  outer taps' weight 0), down over the final box; the final level written back into the level's
  own texture. 7 taps a texel a pass, two of them of weight 0, against 25, and a temporary stored
  and read again.

Lines: once `rd: shadow levels: the tent's empty skip: level 0's mask 159x96 (cells of 8 x 8
texels) before its tent, the tent 0 at once where every cell it reads is 0 (the same bytes;
replay 857, reported once)` and `rd: shadow levels: the tent in two passes: level 0 across into
its temporary, then down into the level, each over its box (the one pass's bytes; replay 857,
reported once)`; where the mask's shader or pipeline cannot be made `rd: shadow levels: the tent's
empty skip could not be made on vulkan (mask made, tent missing): the tent without it for this
run`; the 10 s clause after the shadow levels' `; shadow tent: 1065 masks, 1065 tents with the
empty skip, 0 in two passes in 478 replays (3.0, 3.0 and 0.0 a shadow; the same bytes as the one
pass)`, where either form ran; `rd_replay_tool --stats` `stats: shadow tent: 3 masks, 3 tents with
the empty skip, 0 tents in two passes (the empty skip asked, the tent in one pass (ICO_RD_SHADOW_FINE_TENT=1); the run's switches, not this record's counts)`. Counts:
`RdPerfRecord.shadowFineMasks`, `shadowFineSkipTents`, `shadowFineTwoTents`. Tests:
`rd_shadow_skip_ab` and `rd_shadow_skip_sabotage`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)), `rd_shadow_fine` (the clause and
the words; a tent's texels touch at most two cells a side up to the cap), `shaders_table` (the two
entries on every backend).

### The first step's columns once

The first level's step at the owner's Pixel sums, at each SHADOW0 texel whose count is not 0, a
box of 6 or 7 count columns by 5 or 6 rows, each texel weighted by its column's and its row's box
weight, the column's weight and wrapped index computed again at every row (`shadowres_step_ps`).
The two-pass tent's price shows that on this tiler a level pass's arithmetic is its cost, so a
form computes each column's weight and index once a texel (`shadowres_step_hoist_ps` and
`shadowres_step_stencil_hoist_ps`, the step built with `SHADOWRES_STEP_HOIST`, up to 8 columns:
7 at the cap's scale), then sums the rows as before: the same operations on the same values in the
same order, so the same bytes. Not the default; the tests' `ICO_RD_SHADOW_FINE_STEP=hoist` and
the rc bench's candidate "the shadow levels' first step with its columns once" price it. Lines:
once `rd: shadow levels: the first step with its columns' weights and indices once a texel, not
at every row (from the stencil; the same bytes; replay 857, reported once)`; where its entry
cannot be made `rd: shadow levels: the first step with its columns once could not be made on
vulkan (from the stencil): the step as it is for this run`; the 10 s clause `; shadow step: 359
first steps with their columns once in 478 replays (the same bytes as the step at every row)`
where it ran; `rd_replay_tool --stats` `stats: shadow step: 1 first steps with their columns once
(asked)`. Count: `RdPerfRecord.shadowFineHoistSteps`. Tests: `rd_shadow_skip_ab`'s hoist arm,
`rd_shadow_fine`.

## The shadow count's colour

The count target (a temporary at the scene's scale, 2364 x 1080 on the phone) is the colour of the
volumes' pass, and of the reset's own pass in a frame whose reset no volume pass took (`stencil
clear` in the pass list). Its colour from the reset to the resolve is never read:

- the volumes write only the stencil (`rd__shadow_volume_key`: colour mask 0);
- the seven draws' pass clears the colour at its load (`doShadowResolve`: `RHI_LOAD_CLEAR`);
- the one draw at scale 1 writes every texel of it (its load DONT_CARE); above 1x it leaves it
  undrawn, and every texture read of the count target until the next reset takes the reduced
  count instead (`resolveTexture`, `s_shadowRedFor`; `rd__shadow_count_read` reads the reduced
  count too);
- Shadow.c is its one user (`rd_shadow_count_target`: the reset, the volumes, the resolve and the
  chain's level 0 after it), the premise the one draw already rests on.

So, under the store plan, a pass on the count target while the stencil window of its depth is
open (from the reset on; the resolve closes it) leaves the colour neither loaded nor stored when
it would have loaded it (`port/render/rd_store_plan.c` (`rd__store_plan_count_color`), called from
`beginPass` and `flushStencilClear`): `RHI_LOAD_DONT_CARE` and `RHI_STORE_DONT_CARE`. A colour the
pass clears (a pending clear, the seven draws' pass) keeps its ops, and so does a named target as
the count (the self-test's SCENE). On a tile-based GPU that is the count target's 9.7 MB read into
the tiles and 9.7 MB written back at each such pass, a replay; the new-target clear before the
walk wrote it once more (`rd__clear_new_targets`, the pool's rule for every temporary), which the
tile-based classes now leave undrawn where nothing reads it before its resolve ([the next
section](#the-shadow-volumes-in-the-scenes-pass)). `[dev] store_plan = false` keeps every colour as before (the A/B). The counts:
`storeColorDropped` (the window's `; stores: N depth and M colour stores dropped ...`, now about
1 a replay in gameplay) and `shadowColorDropped`; the log says once

    rd: store plan: the shadow count's colour (2364x1080, 9.7 MB) is neither loaded nor stored while the count is made (the volumes write only the stencil; the resolve writes the colour, or the reduced count stands for it above 1x); reported once

With `ICO_RD_STORE_POISON=1` the dropped load clears the colour to 0x5A instead (lavapipe keeps
an attachment's contents whatever its ops say), so a reader would show it: `rd_shadow_test` case p
(the count, the levels and SCENE byte for byte with the plan off and on, through both paths, at
1x, 2x and 1931 x 1093 texels; above 1x on the one draw the count target holds the poison at every
texel) and `rd_store_plan_ab` (every named target byte for byte over the corpus, the colour stores
dropped the same under the plan and the wrong plan).

## The shadow volumes in the scene's pass

The reset ended the scene's pass and the volumes drew in a pass of their own, the count target
with SCENE's depth: on a tile-based GPU that pass loaded SCENE's depth into its tiles and stored
it again with the stencil, after list 0's pass had stored the same depth (the PowerVR phone's
log of 2026-11-02, the heavy stage 6 room: `list 3 temporary 2366x1080 8 draws 1.18 ms`, about 23 MB a
replay). Now, on the tile-based classes (`RdProfile.shadowMerge`), the volumes are drawn in the
scene's pass that is open at the reset, when that pass began with the stencil cleared to 0 (the
frame's clear of the depth taken as its load op) (`port/render/rd_shadow_merge.c`, header
comment):

- **The arm.** `beginPass` (after the pass area) hands every pass to `rd__shadow_merge_arm`. A
  pass on a target with its own depth whose stencil load is a clear to 0, with a shadow reset on
  that depth later in the replay (the store plan's scan notes the resets,
  `rd__shadow_merge_scan_reset`), single-sampled, without an area, outside a pass window, the
  exact blend, GS state as shader data and the VU pass split, stores its stencil (2.6 MB at the
  phone's size; list 0's pass stored none before).
- **The take.** `doShadowReset` asks `rd__shadow_merge_take`: the reset the pass was armed for,
  that pass still open, no clear or reset pending, not a storage or MSAA pass, the count target of
  the pass target's size, scale and format. Then the reset opens the stencil window and records
  nothing: the stencil the pass cleared stands for the reset's clear.
- **The volumes.** `doShadowStrip` draws each strip on the open pass's colour target
  (`rd__shadow_merge_color`), which it never writes (`rd__shadow_volume_key`: colour mask 0),
  with the same pipeline but for that attachment's format (the same RGBA8), FrameCB and scissor
  (the same geometry). A strip under DATE or sampling a target, or a pass ended among the
  strips, sends the rest to the volumes' own pass, whose stencil is loaded (the window is open):
  what the armed pass stored.
- **The resolve** ends the pass before it reads the stencil, as before (`rd__shadow_one_draw`,
  or the seven draws' pass).

Why the same bytes: the stencil's bits 0-5 are what the reset would have left (cleared to 0 when
the pass began; the only pipelines that write those bits are the volumes', `shadowStencil`, and a
reset window on the depth before this one would have ended the pass at its resolve; DATE's set
and clear write bit 6 alone, which neither the count nor the seven draws read, and `INCR_WRAP` /
`DECR_WRAP` under the write mask 0x3F give the same bits 0-5 whatever bit 6 holds); the depth is
the same values tested the same way (stored and loaded back bit for bit before); SCENE's colour is
never written and the count target's is not touched, whose old pass contents nothing read (the
section above). The draws are the same commands in the same order. A pass armed for a reset it did
not reach stored its stencil for nothing: counted, and logged with why.

**The count target's new-target clear.** The count target is a pooled temporary taken anew each
frame, so `rd__clear_new_targets` cleared its colour before the walk (9.7 MB written at the
phone's size, in the `uploads` piece). The same scan notes, for every temporary a shadow command
draws on, whether its first touch in the replay is a reset and whether any other command (a draw
on it or on its depth, a texture naming it, a copy, a clear) touches it before its first resolve
(`rd__shadow_merge_scan_cmd`). Where the first is a reset, nothing else touches it before the
resolve and the resolve comes, the clear is left undrawn (`rd__shadow_count_clear`, the merge's
switch): the volumes never write its colour, the seven draws clear it at their load, the one draw
at scale 1 writes every texel, and above 1x every read of it after the resolve takes the reduced
count. Under `ICO_RD_STORE_POISON=1` it is cleared to 0x5A instead, so a reader would show
(`rd_shadow_merge_ab`, `rd_shadow` case m). Counted in `RdPerfRecord.shadowClearSkipped`; once:
`rd: shadow volumes: the count target's clear as a new target (2364x1080, 9.7 MB) not drawn: ...
(reported once)`.

The lines: `rd: shadow volumes: drawn in the scene's open pass where it cleared the stencil (...)`
or `... in a pass of their own (...)` at start; `rd: shadow volumes: drawn in SCENE's pass (frame
F, command N): ... (reported once)` at the first; `rd: shadow volumes: in a pass of their own in
frame F: <why> (the first 8, then every 100th: N so far)` for an armed pass not taken; the window's
10 s line `; shadow volumes in the scene's pass: M of R counts, A passes armed, C count clears
not drawn a replay` (`RdPerfRecord.shadowMerged`, `shadowMergeArmed`, `shadowClearSkipped`); the
replay tool's `--stats` `shadow volumes in the scene's pass on|off: M of R counts, A passes
armed; C count targets' clears not drawn`. There is no setting: on the
immediate-mode classes the volumes keep their own pass (it moves nothing through tiles);
`ICO_RD_SHADOW_MERGE=0|1` is the tests' way. The tests: `rd_shadow_test` case m (the count, the
levels and SCENE byte for byte off and on, one render pass fewer) and `rd_shadow_merge_ab` (every
pass dump of its fixtures byte for byte, one pass fewer a reset taken, a reset taken on each).

## The shadow count's step

The European, Japanese, Korean and Chinese discs draw the volume faces with the colours 0x04 and 0xFC;
the North American disc and the 2001 previews (August 6 and June 26) with 0x08 and 0xF8
(`ico2/seki/src/Shadow.c` `emitVolumeStrip` and `emitVolumeStrip_jun26`,
`PAL_NTSCAUG6JUN26`). So the GS leaves 4 n mod 256 on the first group and 8 n mod 256 = 8 (n mod
32) on the second: the step, 4 or 8 (issue 159: earlier the host hook `shadowHostStripPos`
compared the face byte with 0x04 only, so every face of the second group counted as a decrement
and the resolve wrote a near-white count, which the composite turned into a light magenta patch on
the green-grey floors).

- **Recording.** `shadowHostStripPos`'s sign compares the face byte with the disc's own front
  colour (`PAL_NTSCAUG6JUN26(0x04, 0x08)`); `shadowHostReset` calls
  `rd_shadow_reset_step(PAL_NTSCAUG6JUN26(4, 8))`. The reset and the resolve after it carry the
  step in `b[0]`: 8, or 0 for the step 4, so the European disc's commands, its dumps and every
  older dump keep their bytes (`rd__shadow_step` reads it). A dump replays with its disc's step on
  any machine; `rd_replay_tool --list` prints `step N` on both commands and `tris +1 A -1 B` on
  each volume command. A North American dump recorded before the fix has `+1 0` on every volume
  command: its signs were lost at recording, and no replay can bring its shadow back.
- **The volumes** are the same draws for both steps (write mask 0x3F): the stencil's n mod 64
  holds n mod 32 in its low five bits, 32 dividing 64.
- **The seven draws** (`rd__shadow_resolve_pass`, `port/render/rd_shadow_one.c`): step 4, passes
  k = 0..5 add 4 << k, the A pass tests the six bits (`RD_STENCIL_TEST_NONZERO`), the bytes as
  before; step 8, passes k = 0..4 add 8 << k (at most 248), bit 5 has no pass (8 << 5 is 256, 0 in
  eight bits), and the A pass tests the five bits (`RD_STENCIL_TEST_NONZERO5`, read mask 0x1F), so
  n = 32 is no shadow, as on the GS. The bit passes' keys are the same for both steps (the colour is
  the `DrawCB`'s); the step 8 adds one key, its A pass, which the start-up set holds only when the
  running disc counts by 8 (`rd__shadow_disc_step`): the European set keeps its count.
- **The one draw** reads a table of its step (`rd__shadow_table_texel(m, step)`: under the step 8
  RGB 8 (m mod 32), A 0x80 where m mod 32 is not 0), one 64 x 1 texture each, made at its first use;
  `shadow_count_ps` is unchanged.
- **The log.** The first reset of a run logs `shadow count: step 8 (the disc's face colours 0x08 /
  0xF8), five bits` (or `step 4 ... six bits`), again only if the step changes; the self-test's line
  ends with `step N`.
- **Tests.** `rd_shadow_test` case 8: Shadow.c's model recorded under the North American disc
  (colours 0x08 / 0xF8 in the packet, the recorded signs the packet's with both present, `b[0]` 8 on
  the reset and the resolve; the European recordings `b[0]` 0), the step 8's table for n = 0, 1, 31,
  32, 33, 63, 64, 255, -1, -33, and on the device the synthetic volumes' count against 8 n mod 256
  through the seven draws and the one draw, the one draw against the seven draws, every pipeline
  created enumerated.

## The shadow edges above 1x

`shadow_Draw` composites the three blur levels into SCENE in list 3, SHADOW2, SHADOW1 and SHADOW0
in that order (the v4251 frame: commands 3:42, 3:47 and 3:52), each a sprite over the whole frame,
LERP by the texel's alpha (ALPHA blend 4), the alpha test GREATER 0 and DATE against the receiver
mask ([RENDER_POST.md](RENDER_POST.md#shadows)). A level texel covers 2, 4 or 8 GS pixels on each axis
(SHADOW0 is W / 2 x 256 for a frame of W x 448, `namedTargetDesc`), and the named levels stay at
scale 1 at every scale. The composites above 1x read the levels' twins at the scene's
scale instead ([RENDER_POST.md](RENDER_POST.md#the-shadows-levels-above-1x)), which this section's
B-spline does nothing to; what follows is the PS2-size chain (`ICO_RD_SHADOW_FINE=0`). On a SCENE at scale s each
composite therefore steps 1 / (2 s), 1 / (4 s) or 1 / (8 s) level texels a texel, under half a
texel on both axes whenever s > 1.

Flagged `DF_ABOVE1X`, `sprite_above1x` takes the cubic B-spline for them as four bilinear taps
(`sprite_bspline4`): about 268 lane-ops a pixel against about 103 for the plain path (the pixel
diet's DXC walk of the composite), on three full-frame draws. `rd__sprite_above1x`
(`port/render/rd_fx_plan.c`, which `fillDrawCB` in `rd_replay.c` calls with the shadow count's
GS-size texture) leaves a pass unflagged when its texture
is a shadow level (`rd__shadow_level`, `port/render/rd_core.c`) and `RdProfile.shadowBspline` is
off, the default on every class. `sprite_ps` then samples as at 1x: `gs_sample`, one hardware
bilinear tap at the texel's interpolated UV, which `setUvShift` places at the GS's coordinate of
the texel's centre. TFX, TEXA, the alpha test, the blend and DATE are the same code either way, in
one shader; the work buffers' draws onto the frame are sampled the same way
(`rd__work_class`). Every other `DF_ABOVE1X` pass keeps its kernel: the softening's SCENE into AA0
(the box), the reduction's fallback sprite, and a sprite that magnifies another scale-1 target that
is not a work buffer more than twofold (a render-to-texture block at its GS size, from 3x).

**What changes on screen.** Only the penumbra. Where a level is constant over the two kernels'
joint support (level texels i0 - 1 to i0 + 2 about the sample point, i0 = floor(u - 0.5)) both give
the same bytes; inside it the bilinear is a little sharper (a level texel's spread has a standard
deviation of 0.41 texel against the B-spline's 0.58) and its slope changes at each level texel, so
along a diagonal shadow edge the steps of the level grid (4, 8 or 16 texels a level texel at 2x for SHADOW0..2)
can show where the B-spline rounds them off. The expected size is up to about 10 to 15 levels of a
channel along the edges, none elsewhere; at 1x nothing changes (no pass is flagged at scale 1).
The orchestrator's A/B measures it on the dump corpus at Enhanced 2x (`rd_replay_tool --pass-dump`
with `ICO_RD_SHADOW_BSPLINE=1` against the default); whether it is visible decides an Options row.

**The switch and the lines.** `[dev] shadow_bspline = true` (`ICO_RD_SHADOW_BSPLINE=1`,
[CONFIG.md](CONFIG.md)) sets `shadowBspline` and the composites take the B-spline again (the A/B,
[DIVERGENCES.md](DIVERGENCES.md#video) VD-18 and VD-24). The profile's start line and the summary
say `shadow edges: bilinear` or `shadow edges: b-spline ([dev])`; the first composite that takes the
bilinear above 1x logs once

    rd: shadow edges: the composites above 1x take one bilinear tap (SHADOW2 at scale 1 into a target at scale 2x2, as at 1x); [dev] shadow_bspline = true draws the cubic B-spline (reported once)

and `rd_replay_tool --stats`' `draws resampled above 1x` does not count the composites
(`RdPerfRecord.a1xDraws`).

**Tests.** `rd_shadow` (`port/render/test/rd_shadow_test.c`, case s) draws each composite alone at
scale 4: by default not flagged and within 3 levels of the float bilinear of the level at each
texel's UV, then with `shadowBspline` flagged and within 3 (4 on the fixed-function blender) of
`above1x_ref.c`'s B-spline. `rd_shadow_edges` (`rd_shadow_test edges`, case x) records the same
frames at scale 2 (the synthetic volumes, Shadow.c's model, a rectangle at +7/16) with each kernel:
the levels byte for byte, no pass above 1x with the bilinear and at least the three composites with
the B-spline, and SCENE byte for byte at every texel except where a composited level is not
constant over the joint support widened by one texel for a rounding tie (level texels i0 - 2 to
i0 + 3: N = 3 level texels, 12, 24 and 48 SCENE texels for SHADOW0..2 at 2x), with some texels
differing (the histogram of |d| is printed).

## The store plan

A tile-based GPU loads every attachment a pass loads into its tile memory when the pass begins and
writes every attachment it stores back when the pass ends. SCENE's depth (D32F with its stencil) is
about 10 MB at 2364x1080, and on the PowerVR phone each full-frame touch of the picture costs about
1 ms (its per-pass timing, `[dev] perf_passes`); every pass drawn on SCENE has SCENE's
depth bound (`prepareDrawEx` binds the state's depth whatever the Z test), so before the plan each
such pass loaded and stored it, read or not. `RdProfile.storePlan` (on for every device class,
`port/render/rd_profile.c`) drops those loads and stores where the depth is provably not needed.

**The scan.** At the head of each replay (`replayFrame`, before `rd__clear_new_targets`; an
interpolated present's blended frame too), `rd__store_plan_scan` (`port/render/rd_store_plan.c`)
walks the replayed lists with their state, numbering the commands in order (state commands
included, from the first replayed list), and records for every depth texture the last command that
touches its depth or stencil:

- a draw (screen prims, the VU draws, a post sprite) on the state's depth with the Z test on (ZTE
  and not ALWAYS), Z write on, DATE on (the stencil bit) or PRIM.AA1 (its stencil pairs); DATE on a
  post sprite other than the reduction's is no touch (`planPost`): every such sprite is drawn
  through the fx shaders, which test DATE against the destination alpha they read (the snapshot,
  or the attachment by local read: [RENDER_POST.md](RENDER_POST.md#post-passes)) with no stencil test in
  their pipelines, and only `doScreen` and the VU draws take DATE's stencil bit; the reduction's
  hardware sprite on a scaled target is a `doScreen` draw, so its DATE stays a touch;
- a draw whose texture is a target's depth view (`RD_VIEW_DEPTH`);
- the three shadow commands (the stencil count and the volumes' Z test);
- the fog: the state's depth, the colour target's and a depth view the texture names; a fog that may
  arm the crack fill (`rd__crack_fill_may`), or a picture without fog that takes it, touches SCENE's depth again from list 7 on, at the first
  command `rd__crack_fill_place` does not let the fill wait past (or the walk's end), as the command
  before it (the fill reads the depth there; the walk may draw it earlier, never later), so every
  pass begun up to there keeps the store, and the last store's cut (below) does not take the pass
  open there (`PlanDepth.late`);
- a command type the scan does not know: every depth.

Copies, exact blends and clears touch none (a clear only writes). The walk counts the same numbers
(`g_rdStoreOrd`, set for each command and past each list's last).

**The rule.** A pass begun while command k is replayed holds the work of command k and later ones
only: a screen run or a VU merge is flushed into the pass it was recorded in, a pending clear or
shadow reset is recorded no earlier than the command that needs it, and the blur fold reads ahead,
never back. So when a depth's last touch lies before k, nothing in that pass or after it reads or
writes the depth: `beginPass` (through `rd__store_plan_pass`) sets its load and store to DONT_CARE
(a pending clear stays a CLEAR load) and the stencil's with it, unless the shadow window is open on
that depth (`rd__stencil_live`). Every other pass keeps its loads and stores, but for the pass that
holds the last touch: `beginPass` cannot know where the walk ends a pass, so it still stores the
depth unless the last store (below, "Passes cut") proves the walk keeps that pass open until the
touch is done. Not planned
either: the passes into SCENE_MS (the MSAA epoch), and the passes begun outside `beginPass` (the new
targets' clears, the shadow reset's own pass, the crack filler's own pass (it binds no depth), the MSAA resolves). The
colour attachments are all stored: the colour's readers (texture reads of a target, copies, the
present, the feedback kept across ticks, a keep frame's retained DISPLAY) are not provable at a
pass's begin. The one exception is the shadow count's colour while the count is made, which no
one reads ([The shadow count's colour](#the-shadow-counts-colour)): `storeColorDropped` counts
those passes.

On the PowerVR phone's 2x frame (its dump at 2.189, read from `rd_replay_tool --list`)
the last touch of SCENE's depth is list 5's fog meshes (GEQUAL tested); after it SCENE's depth is
bound by list 11's screen sprites (a screen draw binds the state's depth whatever its Z test; a post
sprite without a Z test or Z write binds none, `rd__blur_key`), so those are the passes the plan
drops on that frame. The fog's own pass and list 5's keep their stores.

The fades fold ([RENDER_POST.md](RENDER_POST.md#the-fades-fold), `port/render/rd_fades_fold.c`) plans before
the scan from it (`rd__fades_fold_scan` at the head of `rd__store_plan_scan`): list 11's last
full-frame lerp sprites (the brightness, the fade, the letterbox bars) are applied by the reduction
and not drawn, and the scan does not count them (`rd__fades_fold_skip` on their numbers). Where
list 11 then has no other draw, no pass on SCENE begins in it at all: SCENE's colour is neither
loaded nor stored for it (the store plan only ever drops depth), and the letterbox, which writes
Z, does not make list 11 the depth's last touch. A bar folds only where nothing reads that Z: not
under the effects depth, and not once a replay found SCENE's depth read before its clear (the
fold's own once-a-run line, beside the plan's one below). The folded frame's SCENE (its pass dump's
`SCENE.png`) holds the picture without the sprites, by design, as WORK2 does under the glow's
mask; DISPLAY is the frame's picture.

**After the replay.** The plan treats a depth as touched after the replay (every pass keeps it) when:

- the present reads SCENE's depth: [video] effects_depth (`RdSettings.effectsDepth`) with an
  effects program loaded (ReShade, vkBasalt: `rhi_injector_name`; never on Android), or the tests'
  `rd__force_effects_depth` (`depthBlit` in `port/render/rd_present.c`, also on a re-shown present;
  `rd__effects_depth_wanted` is the present's own test, `depthWanted`). The setting alone reads
  nothing: it is on by default, and a plan that kept SCENE's depth on the setting alone dropped no
  store on any phone (the PowerVR phone's log said `stores: 0 depth ... dropped` in every 10 s line
  while `rd_replay_tool`, whose settings have it off, dropped list 11's on the same frame). The scan
  says which holds, once a run: `rd: store plan: [video] effects_depth is on but no effects program
  reads it: SCENE's depth stores are planned`, or `... the present reads SCENE's depth for an
  effects program ([video] effects_depth): its stores are kept`. The fades fold asks the same
  (`rd_fades_fold.c`);
- a replay found the depth read before its clear (the head clear `RDC_CLEAR` with depth, or the new
  target's clear): a frame drawing on the depth the replay before left, as a keep frame
  (`rd__first_list`) would if its lists 11 and 12 tested SCENE's depth. That depth's stores are kept
  from then on and the log says so once (for the first four a run):

      rd: store plan: SCENE's depth is read in list 11 before this replay clears it (frame 1234, a keep frame): its stores are kept from now on (the replay before had dropped its last store: this picture may show a depth left undefined)

  The last clause appears only when the replay before had dropped that depth's last store: that one
  picture may show it (in practice the memory holds what the last stored pass left, above). Every
  frame of the dump corpus that touches a depth (the VU stage list's and the phone's, read with
  `rd_replay_tool --list`) clears SCENE's depth at list 0's head before any read, and the 2D frames
  touch none; one frame (the issue-95 loss frame) Z-tests list 11's text against SCENE's depth, so a
  keep frame drawing such text would be the first case of this rule.

  A target with `clearPending` set (made, made again at a new size, or handed back by a self-test)
  is cleared by `rd__clear_new_targets` after the scan and before the walk, so no earlier replay's
  depth is in it: a read before the frame's own clear reads that clear, is not a carried read and
  keeps nothing (`planDepth` counts that clear as command 0). The log says so for the first eight a
  run, then every 100th:

      rd: store plan: SCENE's depth is read in list 3 before a clear in frame 0, the target new this replay: not a carried read (1 so far)

  The shadow count's self-test (`port/render/rd_shadow_selftest.c`) is such a frame (frame 0, list
  3: the reset, the volumes and the resolve, no clear of its own), replayed twice (the one draw, then
  the seven draws). Each replay starts SCENE from its clear (`run` sets `clearPending`): were only
  the first to find SCENE cleared, the second would read the depth the first left, a carried read,
  and the keep would hold SCENE's depth stores for the whole run on every device (the line
  `SCENE's depth is read in list 3 before this replay clears it (frame 0)` at the start, then
  `stores: 0 depth ... dropped` in every 10 s line). A self-test frame that reads a depth before
  clearing it starts the target from its clear the same way;
  `rd_store_plan` (below) holds this for the start's self-tests at two scene sizes;
- a caller read the depth back (`rd__read_target_depth`, the tests): kept from then on, logged
  `rd: store plan: SCENE's depth is read back: its stores are kept from now on`;
- the replay has a pass window (`rd_replay_tool`'s bisect reads targets mid-frame): no plan at all.

**The live path.** The window's replays run on the render thread (`rd_thread.c`
`rd__replay_frame_async`), an interpolated present's blended frame (`rd_interp.c`, then
`rd__present_blended` in `rd_reshow.c`) as a game frame: the same `replayFrame`, the scan, the walk
and the record (`g_rdPerf`, filled by the replay's thread and queued by `rd__perf_end`;
`rd_perf_pop` on the window's side sums it under the queue's lock). A re-shown present replays the
empty keep frame: no pass, nothing planned. So the live picture and `rd_replay_tool` on its dump
plan the same passes where the settings agree.

**Nothing dropped.** A planned replay that had a pass with a depth bound and dropped no store says
why at its end (`rd__store_plan_end`, the first eight a run, then every 100th), for SCENE's depth
where the replay has it, else the first depth with a pass:

    rd: store plan: nothing dropped (frame N): SCENE's depth last touched by the fog in list L at command K; M passes began after it with the depth bound (P in all): kept for an effects program ([video] effects_depth) (C so far)

The last touch is the command's type (`the crack fill` for the fill's read), its list and its index in the list (`not touched in the
frame` without one); the passes counted are those begun after it with the depth bound; the reason
is the first of those passes' (the drop's own order): `stencil live (a shadow window open on it)`,
`kept for an effects program` (the present's read for ReShade or vkBasalt, the one reason that
names [video] effects_depth), `kept for the upscale point after the lists` (the temporal upscaler's
depth input), `keep (a read before the clear or a readback) since frame F`,
`anyTouch from command type T in list L at command K` (a command the scan does not know), or `last
touch in the last pass` when no pass began after it (`more depths than the plan holds` past 64).
Where no pass began after it but the depth is read after the replay (an effects program, the
upscale point, a keep), that reader is the reason, not `last touch in the last pass`: the last
touch's own pass kept its store for it (list 11 drawn without SCENE's depth while the depth is read
after, `rd_tail_depth.c`, leaves no pass after the touch).
The record carries it (`RdPerfRecord.storeWhy`, `RD_STORE_WHY_*`), and the 10 s line's parenthesis
adds `; nothing dropped in N replays, M of them: <reason>`, the block's most frequent.

The passes the plan drops lie after the depth's last touch and draw nothing into it, so a device that
skips the write-back leaves the memory as the last stored pass wrote it; Vulkan calls the contents
undefined, which only matters to a reader the plan does not see (the next frame, above).

**The backends.** Vulkan passes the ops through (`port/rhi/vk/vk_cmd.c`: dynamic rendering's
attachment ops, or the legacy `VkRenderPass` cached by its ops, its pipelines made against the
ops-free compatible pass). Direct3D 12, Direct3D 11 and OpenGL ignore the store ops and keep the
contents (`d3d12_cmd.c`, `d3d11_cmd.c`, `gl_cmd.c`; no `DiscardResource` or
`glInvalidateFramebuffer`: those backends run on desktop GPUs, where nothing is gained). lavapipe
keeps the contents whatever the load and store ops say (measured with a two-pass probe on Mesa
25.0.7: a DONT_CARE load, store or both left the colour, the depth and the stencil as the first pass
cleared them).

**The switch and the lines.** `[dev] store_plan = false` (`ICO_RD_STORE_PLAN=0`,
[CONFIG.md](CONFIG.md)) keeps every load and store; the profile's start line and the summary say
`depth stores planned` or `depth stores kept ([dev])`. `ICO_RD_STORE_PLAN=all` (tests only) drops
every depth store and keeps the loads, a wrong plan (`depth stores all dropped (test)`). The window's
10 s line about the uploads ends with

    ; stores: N depth and M colour stores dropped a replay of P passes (planned; [dev] store_plan)

(the means per replay; `every store kept` when no replay planned). While the keep holds depths of
the last planned replay, the parenthesis also names them: `(planned; K depths' stores kept (a read
before the clear or a readback), SCENE's since frame F; [dev] store_plan)`, the target and frame of
the earliest such keep (`RdPerfRecord.storeKept`, `storeKeptTarget`, `storeKeptFrame`) and `rd_replay_tool --stats` prints
`stores: N depth and M colour stores dropped a replay of P passes (D with a depth; store plan on)`
(`RdPerfRecord.storeDepthDropped`, `storeColorDropped`, `storePasses`, `storeDepthPasses`,
`storePlanMode`; [TESTING.md](TESTING.md)).

**The tests.** `rd_store_plan` ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md),
`port/render/test/rd_store_plan_test.c`)
runs the start's self-tests at two scene sizes and synthetic frames on lavapipe: no keep after the
self-tests, a new SCENE read before the frame's clear not kept and the next frame's drop in force, a
frame reading the depth the replay before left kept from then on, its record naming the keep; the
phone's frame 5354 in shape dropping list 11's store with the effects depth setting on and no
program, none with the effects depth in force (said why), and the records' drops reaching the 10 s
text.
`rd_store_plan_ab` replays the corpus and the phone's frame
with every store kept, with the plan and with every depth store dropped, under
`ICO_RD_STORE_POISON=1`: a load the plan leaves undefined (a load it made DONT_CARE, or a load after a
store it dropped) clears the depth to 0.5 and the stencil to 0x5A instead, the garbage a tile-based
GPU may leave, since lavapipe itself keeps the contents. The plan must give every target byte for
byte; dropping every depth store must change some target.

## The pass area

A tile-based GPU loads a pass's attachments into its tiles when the pass begins and writes them
back when it ends, over the pass's render area. The render area (`RhiRenderPassDesc.area`; Vulkan
`VkRenderingInfo` and `VkRenderPassBeginInfo` `renderArea`, offset and extent) bounds the tiles a
pass loads and stores, so a pass whose draws leave whole 32 x 32 tile columns or rows of SCENE
untouched moves only the tiles they touch.

**What it was made for, and what it finds on the phone.** On the PowerVR phone at Resolution
Auto (SCENE 2364 x 1080) the aura's paste into SCENE is a pass of its own with one draw (`aura
SCENE 2366x1080 1 draws 2.83 ms` in a stage 6 block of the phone's log of 2026-11-02 at 11:42), and it was
taken for a sprite of FEED128's 212 x 128 GS pixels, 11 % of the picture. It is not: FEED128 is
the paste's texture, and the sprite is the frame's own rect (`staticBlur.c`
`pasteFeedBackAreaToFB` and `addWork1ToFB` draw `rect`, the frame from -w/2 to w/2, with FEED128's
UVs stretched over it). The phone's F12 dump of that session (frame 1186) holds it as list 8 command 55, rect
(25984,29184)-(39552,36352) at 848 x 448 GS pixels, UV 8..3400 x 8..1800 (FEED128's 212 x 112
texels); its blended twin holds the same. List 11's pass on SCENE starts with a full-frame sprite
(command 26, (25984,29152)-(39552,36384)). So every pass on SCENE in that frame either draws
over the whole picture or holds a VU draw, the fog or a clear's load, and no pass spares a tile:
that log's `0.0 passes with an area` in every 10 s block is the area doing what it should, not
a missed pass. The 10 s line and the replay tool now say why each pass on SCENE stayed whole
(below); `its draws cover the picture` is the paste's and the fades' reason.

**Why the picture is the same.** The Vulkan specification (`VkRenderPassBeginInfo`, and
`VkRenderingInfo` the same) restricts "the effects of attachment load, store, and multisample
resolve operations" to the pixels inside the render area, and asks that "the application must
ensure (using scissor if necessary) that all rendering is contained within the render area"; the pixels outside
keep what memory holds. A pass whose draws touch no pixel outside its area therefore leaves every
pixel outside as the whole pass would: a loaded and stored pixel no draw touches is written back
unchanged, and a DONT_CARE load or store (the store plan's dropped depth) is undefined in the whole
pass and untouched in the area pass, a depth nothing reads. A CLEAR load clears the whole
attachment, so a pass that takes a clear (a pending clear, a shadow reset as the stencil's load op,
the store plan's poison) keeps its whole target. The RHI cuts every scissor of the pass to the
area (`port/rhi/vk/vk_cmd.c` (`rhi_cmd_set_scissor`)), the default scissor is the area and the
default viewport the whole target (the draws' coordinates do not move); D3D11, D3D12 and OpenGL
ignore the area ([RHI.md](RHI.md#vulkan)).

**The draws a pass holds, before it begins.** As the store plan has it, a pass begun while
command k replays (`g_rdStoreOrd`) holds the work of command k and later ones only. The scan
before the walk (`rd__pass_area_scan`, called from `rd__store_plan_scan` after the fades fold's)
reads the lists with their state once and gives every command a kind (`rd__pass_area_cmd`):

| kind | commands | why |
| --- | --- | --- |
| none | state, NOP, the overlay's text, text the present draws (`g_rd.deferText`), a sprite the fades fold leaves to the reduction | nothing drawn in the walk |
| box | a screen-prim command on a target with its own depth: `rd__screen_area` (the vertices' box padded by two GS pixels, three with PRIM.AA1, through the texel scale and Full pixel's crop, in the scissor; a UI command with and without the mirror's flip; a full-frame sprite widened to the frame's width, as `extendFullFrame` may widen it); the aura's sprite (`RD_POST_AURA`): `fx_rect_vs` covers the target and `fx_sprite_ps` keeps the GS pixels inside its rect, so the rect padded by two GS pixels in the scissor, the box `blurSnapArea` takes for its snapshot | the fragments lie inside the box before the GPU runs |
| whole | the VU commands (meshes, skinned meshes, grids, particles), the shadow commands, the fog, every other post sprite, a screen command under DATE or COLCLAMP 0's wrap, a command on a target without a depth, or whose payload cannot be read | the vertex work decides the coverage; DATE's stencil setup draws over the scissor (`rd__replay_date_take`); a crack fill reaches past every uncovered run of texels anywhere; the reduction's open border, the glow's edge strips, the blur fold and Motion blur: Smooth draw past their rect |
| end | a clear, a copy, an exact blend, a command the walk does not replay | it records outside the pass |

A pass beginning on target c at command k (`rd__pass_area_begin`, from `beginPass`) takes the
union of the box commands on c from k on, up to the first command after k that ends or draws on
another target (E); a whole command on c in between, or command k not a box on c (a pass begun
for a fold, a VU flush, a DATE pass), and the pass keeps its whole target. The walk ends a pass
with an area that is still open at command E (`rd__pass_area_due`, at the top of the command
loop), so whatever E and the commands after it draw goes to a pass with its own area: the area
holds the pass's draws whatever the walk then does. E normally ends the pass anyway (it draws on
another target, or records outside a pass); when it drew nothing and the next pass is on the same
targets, that is one pass more, counted (`RdPerfRecord.passAreaEnds`, "ended early").

**Where.** A pass `beginPass` begins on a target with its own depth (SCENE; FEED128 and the work
buffers are small targets already), single-sampled (not in the MSAA epoch), not a storage pass,
without a CLEAR load, and never under the replay tool's pass window. The union is aligned out to
whole 32 x 32 tiles (`RD_PASS_AREA_TILE`) and clamped to the target, and taken when it is at least
one tile column or row narrower than the target. On by default on the tile-based classes
(`RdProfile.passArea`: Adreno, Mali, PowerVR, Apple, another tiler), off on desktop Vulkan, D3D12,
D3D11 and OpenGL; `[dev] pass_area = auto|on|off` (`ICO_RD_PASS_AREA`, [CONFIG.md](CONFIG.md)) over
it.

**Why a pass stays whole.** `rd__pass_area_begin` counts every pass on a target with its own
depth that it leaves whole, by the first reason that holds (`RdPerfRecord.passAreaWhy`, rd.h
`RD_AREA_WHY_*`; `rd__pass_area_why` for one command):

| reason | words in the lines | when |
| --- | --- | --- |
| SCAN | no scan of its commands | no scan this replay (a pass window), or the command it began at is on another target or size than the scan saw |
| CLEAR | a clear as its load | it takes a pending clear (colour, depth or stencil) as its load op |
| MSAA | MSAA | in the MSAA epoch |
| STORAGE | a storage pass | the exact blend's storage pass |
| BEGIN | begun where no area starts | begun at a command that is not a box on its target (a clear, a fold's or a flush's draw) |
| VU, FOG, SHADOW, POST, SCREEN | a 3D draw, the fog, a shadow command, a post sprite, a flat draw under DATE or the wrap | the first whole command of its run (at its start or before its end) |
| EMPTY | nothing drawn | its boxes are empty |
| LARGE | its draws cover the picture | the union, out to whole tiles, leaves no tile column or row of the target out |

**The cost and the saving.** The scan is one walk of the lists' state with a box for each screen
command and aura sprite on SCENE (none where the area is off); the passes hold the same draws. On
the phone's stage 6 frames it saves nothing (above); a pass of flat sprites that leave tile columns
or rows of SCENE untouched (a menu's or a caption's) loads and stores only the tiles they touch.

**The lines.**

      rd: pass area: on (a tile-based GPU's default; [dev] pass_area = off keeps every pass whole): a pass on the picture whose draws are all flat sprites and shapes with a known place loads and stores only the 32 x 32 tiles they touch (the same picture)
      rd: profile: ...; pass area: on
      rd: pass area: SCENE in list 8 (the aura's sprite): WxH at X,Y of 2364x1080 (N of 2516 tiles loaded and stored; the first 8 such passes a run are named)
      window: per replay ...; P passes with an area (M % of the picture's tiles loaded, K ended early); W passes kept whole a replay (A its draws cover the picture, B a 3D draw, C a clear as its load, ...)

The kept-whole clause names only the reasons that held in the block, as means a replay, and is
left out when no pass on SCENE was whole. The replay tool's `--stats` prints `pass area on|off: N
passes with an area (T of their A tiles loaded), E ended early; W passes kept whole (A its draws
cover the picture, ...)` (whole counts for the replay), and `--pass-times` adds ` area WxH at X,Y`
after a pass's size (`RdPerfPass.ax`, `ay`, `aw`, `ah`).

**The tests.** `rhi_vk` (`renderAreaCell`): a pass with an area over a cleared target leaves the
texels outside it as they were after a draw over the whole target, its scissor set to the whole
target and cut, and a CLEAR load with an area clears the area alone, on both pass paths.
`rd_state` (`rd_state_pass_area_test.inc`): the boxes of a screen sprite and the aura's sprite at 1x,
at the phone's 848 x 448 GS frame in 2364 x 1080 texels and under Full pixel's crop hold every texel
they cover within the pad, and the run of a pass at the sprite, with its reasons (none at the
sprite, a 3D draw before a grid); the phone's paste and fade as the game records them (the frame's
rect, a full-frame sprite) are boxes of the whole target whose passes stay whole because their draws
cover the picture; the reasons' words. `rd_pass_cut` (its fourth cell): on lavapipe with the area
forced on, a pass taking a clear and a pass of full-frame sprites counted as kept whole for those
reasons, none with the area off. `rd_pass_area_ab` replays the corpus and the phone's frames with
the areas off and on (`ICO_RD_PASS_AREA=0`, `1`; lavapipe clips to the area): every target byte
for byte, and on the phone's frames at its setting some pass with an area or `its draws cover the
picture` among the kept-whole reasons ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

## Passes cut

Three passes of a play picture, or parts of them, moved bytes nothing looks at
(`port/render/rd_pass_cut.c`; each behind its own `[dev]` key, `auto|on|off`, auto on on the
tile-based classes, `RdProfile.passCut`). On the PowerVR phone each full-size load or store is about
1 ms per 10 MB. The pass list of the phone's F12 frame of 2026-11-02 (`rd_replay_tool
--pass-times`) shows all three: `reduction DISPLAY 0 draws` then `reduction DISPLAY 1 draws`, `aura AURA_WORK 0
draws`, and the fog's pass storing SCENE's depth though no later pass reads it.

**The clear carry** (`[dev] clear_carry`, `ICO_RD_CLEAR_CARRY`). A clear is pending until the next
pass on its target takes it as its load op (`beginPass`, `rd__take_pending_clear`) or it is recorded
as a pass of its own (`flushClear`), which `endPass` does for whoever ends a pass. A draw that samples
a target not yet in SHADER_READ ends the open pass to put it there (`resolveTexture`,
`doBlurSpriteDraw`), and that end flushed a pending clear of the draw's own target into a pass of
its own just before the draw's pass on it began. The reduction does this every play replay: its
black sprite is DISPLAY's clear (`rd__fx_reduction_clears`), its textured sprite then reads SCENE.
With the carry (`endPassFor` in `port/render/rd_replay.c`), the clear stays pending across that end
when the texture made readable is not its target, no shadow reset is pending and no MSAA epoch is
wanted, and the reduction's pass takes it as its CLEAR load: one 2364x1080 pass fewer a picture
(`reduction 1.0` in the 10 s `passes per replay` line). Exact: a pending clear is recorded before
anything else touches its target (a pass begun on the target takes or flushes it, a transition of
its textures flushes it, any later `endPass` flushes it), only the source's barrier lies between
where it was flushed and where it now goes, and a CLEAR load of the same values over the whole
target (a pass that takes a clear has no area) writes what the clear's own pass wrote.
The frame-size post sprites' plan (`fxDraw` in `port/render/rd_fx_plan.c`) and SCENE's border
repeat (`sceneRepeat` in `port/render/rd_blur_border.c`) end the open pass for SCENE the same way
(`rd__replay_end_pass_for`): the glow's WORK2 fill (`fillWork2`'s sprite, a clear) stays pending
across the end the mask's read of SCENE makes (the repeat first where the border is open, the
mask's own transition otherwise), and the mask's pass takes it: one full-size WORK2 pass fewer a
glow picture (`glow WORK2 2.0 passes 1 draws` in the PowerVR phone's 10 s line of 2026-11-02, the
fill's 0-draw pass and the mask's, is one pass). Where the sun's fans draw into WORK2 before the mask (`dispSun`), their
pass took the fill already, and the mask's own pass stays: SCENE's read ends the fans' pass.

**The clear skip** (`[dev] clear_skip`, `ICO_RD_CLEAR_SKIP`). The constant read (above) draws
WORK0's sprite in AURA_WORK's clear colour without reading AURA_WORK, and with no aura object nothing
else touches AURA_WORK in the replay, yet its clear's pass stored 10 MB. `flushClear` asks
`rd__clear_skip`, which leaves the clear unrecorded when all of these hold: the target is AURA_WORK
or AURA_TAP (no code outside the command lists draws into them or reads them: the present, the glow
hold, the water, the dumps and the interpolation read the other named targets, and the present
SCENE and DISPLAY); the action now walked is the sprite the constant read drew from it
(`rd__clear_skip_served`); the clear holds no depth; and the scan (`rd__pass_cut_scan`, from the
store plan's scan) finds no later command of the replay touching it (a draw into it or on its depth,
a texture of it, a copy or exact blend naming it, a command it does not know; a later clear of it
overwrites it and is not a touch). The memory then holds what was there before the clear while the
frame's picture of the target is the clear, so the clear is kept as a lazy clear (target, colour
texture, colour) and drawn where anything could see the difference: at the start of a later replay
whose first touch of the target is not a clear of it (`rd__clear_skip_begin`, from
`rd__clear_new_targets`), and before a read of the target outside a replay
(`rd__clear_skip_readback`, from `rd__read_target`: the replay tool's PNGs, the tests). A clear of the
target recorded or taken later, a new texture (`clearPending`) or a new context forgets it. Every
read of the target therefore sees the clear's bytes, as without the skip. Expected: one 2364x1080
pass fewer a picture in play (the phone's 0.11 ms plus a tiler's cost of a pass).

In play the aura's clear is no RDC_CLEAR: `auraInspireBefore` draws a black sprite over all of
AURA_WORK, which the walk makes a pending clear (`blurSpriteClears`), so to the scan every replay's
first touch of AURA_WORK is a draw. Drawn at the start of each such replay, the lazy clear only moved
the 10 MB store from the aura into the stretch before list 0 (the 10 s line `stores a picture by
target`: `before list 0` one 9.7 MB colour store for each clear skipped, besides the shadow count's
new-target clear once a game frame). **Held to a self-test:** with it on, the PowerVR phone showed
wrong textures or geometry on the guards and the statue of the hall's opening cutscene (list 0's
`sinkan_*_model` and `sekizo01`, [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md)), cause not found.
What was ruled out, by reading the code: a first touch that reads the target (`firstSprite` is set
for a post sprite drawn into it alone, `rd_pass_cut.c` `rd__pass_cut_scan_cmd`); the crack fill's or a
blur's swap (`endPass` and the transition flush the pending clear first); a sprite over part of the
target (the pended clear is its pass's load op); the frame slots and a held frame (the scan and the
walk count the same commands; the lazy list is wiped with a new context); a first touch the walk
never reaches (turned off for the run, logged); a reader outside the walk (`rd__read_target` records
the clear first); a clear taken by the wrong target (the take checks the target and its texture).
Measured: the next candidate's on-device bench replayed the hall's frames with it on and off (0 of
645 pictures differed), and the sync validation cells on the fake PowerVR are clean. So it is either
timing the quiet replays do not reproduce, or not this path. **In a release and a release
candidate** (the owner's word of 2026-12-05) it is on where its start-up self-test passes
(`rd_clear_due.c`, `RD_CHECK_CLEAR_DUE`, run where asked: the build's default,
`ICO_RD_CLEAR_DUE=check`): the aura's frames at AURA_WORK's size in two
sequences replayed back to back (a fill, three aura frames, one whose sprite covers AURA_WORK's left
half; two more aura frames and a half one) with the pending forced off and on, AURA_WORK and WORK0
read back after each half frame: the same bytes, the pending taken at least twice;
`ICO_RD_CLEAR_DUE=sabotage` drops the pended clear in the on arm, so it must refuse. That checks the
path's arithmetic on each device, not the timing. Until the fix below
it refused on every device it ran on (lavapipe and every candidate on the Pixel 4 XL): `failed at
WORK0 after the first half sprite, texel 0: 08101840 for 04280C60`. The pended clear was noted for
the constant read (`rd_const_read.c`) as of its touch, the half sprite, so WORK0's sprite, the next
action, took all of AURA_WORK as the clear's colour (kLazy through the grey sprite's MODULATE,
08101840) instead of reading the sprite's half and the clear's (04280C60). The note now holds as of
the action before the touch (`rd__const_note_before`), and `rd_pass_cut` 2d holds it. `rd: pass cut: the
lazy clear pended at the first touch: on (self-test passed: ...) | off for the run (self-test ...)
| not applicable here (the clear skip is off)` at start; the rc bench row is each way
(`AURA_WORK's clear drawn at the replay's start (not pended at its first touch)` where it is on).
`ICO_RD_CLEAR_DUE=1` turns it on for the tests without the self-test (`rd_pass_cut` 2b,
`rd_pass_cut_repeat_ab`, the four `rd_pass_cut_syncval_*` cells), `0` off, and `rd: pass cut: the
clear skip's lazy clear pended before the replay's first touch: on|off (...)` says which and why.
With it on, where the replay's first
touch is a post sprite drawn into the target (not reading it), `rd__clear_skip_begin` keeps the
lazy clear and the walk pends it just
before that command (`rd__clear_skip_due`, the list loop in `rd_replay.c`): from there it is a
pending clear like any other, taken as the load op of the next pass on the target or recorded before
anything else touches it. When the sprite is the black one its own clear of the target, pended next
with nothing between, replaces it (`pendClear`, `rd__clear_skip_overwritten`): the target's colour
is written whole by that clear before anything reads it, so no clear of AURA_WORK is drawn in the
replay at all, and the WORK0 sprite's constant read skips the new clear again. A sprite that is not
a clear (an aura object drawn first, a part of the target) finds the pended clear first. A lazy
clear kept for a command the walk did not reach turns this off for the run and says so (`rd: pass
cut: <target>'s clear was to be pended before the frame's command N, which the replay did not
reach: ...`); the first replacement is said once (`rd: pass cut: AURA_WORK's clear left undrawn by
the replay before not drawn either: ...`). `rd_pass_cut_test` (2b) replays the aura's frame twice
(the same render passes both times, one clear skipped each, WORK0 the same bytes) and then a first
sprite over half of AURA_WORK (the other half the clear's colour); 2c runs the self-test asked
(passed, the default on by it) and sabotaged (refused at a texel).

**The last store** (`[dev] last_store`, `ICO_RD_LAST_STORE`). The pass begun at command k on colour
cid and depth did whose depth's last touch t lies at k or after has its depth and stencil stored
DONT_CARE (loaded as before) when the walk is known to keep it open until command t is done; every
later pass on that depth then begins after t, where the plan neither loads nor stores it. Known, by
the walk's code, when:

- the pass is a draw's own (`rd__last_store_arm` in `bindDrawEx`), its depth loaded (not a pending clear's pass), the plan in force, no shadow
  window open on the depth, no command the plan does not know after k, the depth not kept past the
  replay;
- no MSAA epoch is wanted, the blend is fixed-function (no storage pass switch), GS state as shader
  data is off, there is no pass split and no pass window;
- command k is a screen-prim or VU draw on cid with did bound, DATE off, COLCLAMP 0's wrap off, not
  sampling its own target or a depth view (after `bindDrawEx` begins its pass such a draw records
  only into it; a texture of another target was made readable by `prepareDraw` before the pass
  began), or the fog on the local read with no probe wanted and no edge read due
  (`rd__last_store_fog`, said by `doFog` before it begins anything: those two end the pass after the
  draw to copy the depth), or a post sprite on cid with did bound (its Z test or Z write) that the
  fx plan draws without the local read (the constant fold, the premultiplied blend, the alpha
  alone: `rd__last_store_post`, said by `fxDraw` just before its `bindDraw`, whose begin is then
  followed by the sprite's draw and nothing else of the command; not for the reduction, the motion
  blur, or a textured flare's or bloom's sprite, whose callers may draw again in the command: the
  border strips, Motion blur: Smooth, the glow's edge strip);
- every command after k up to t is a state change, a NOP, overlay text, or such a draw on cid with
  did bound whose texture, if it samples another target's colour, is that target's in SHADER_READ
  when the pass begins (`drawOn`).

The last condition is exact: `resolveTexture` ends the open pass for another target's colour only
to put it in SHADER_READ (`endPassFor`, then the barrier); from the pass's begin to t only draws on
cid with did bound run, and a draw's barriers only put its own texture in SHADER_READ, so a target
already there stays there and no draw between ends the pass for it. A target not there yet (drawn
since its last read) still ends the pass, and the pass begun at that draw is the one taken.

Every other place the walk ends or begins a pass (`endPass`, `beginPass`, `takeSnap`,
`dateSnapshot`, `doScreenWrap`, `doExact`, `doCopy`, the shadow commands, the fog's other paths,
`blurSwapTarget`, `doBlurSpriteDraw`, the pass area's end, the fx plan, the blur border, the crack
filler, the aura box, Motion blur: Smooth, the shadow's own pass, the pass split, `dstPassMode`, the
MSAA epoch) lies on a path those commands do not take; the pass area ends a pass with an area only
at a command no area run holds. A guard (`rd__last_store_end`, in `endPass`) turns the cut off for
the run and logs it if such a pass ends before command t is done (a missed path; the store plan's
poison shows the lost depth in `rd_pass_cut_ab`). Above 1x under Enhanced the crack fill reads
SCENE's depth from list 7 on (after the glow's `cleanUpFB`, or in the aura's paste pass), after the
scene pass that holds the fog and lists 4-6, so that pass keeps its store (`PlanDepth.late`, the scan above); at 1x and under Original, where nothing
fills, the cut takes the pass holding the depth's last touch as before: on the phone's frame at 1x
the fog's pass, whose store (13 to 20 MB, about 1.3 to 2 ms on the phone, an estimate) goes. Like the plan's other drops, the depth is then undefined
past the replay; a later replay that reads it before its clear is kept as the plan keeps it.

**How often, on the phone.** That log's stage 6 blocks say `1.0 depth stores dropped at the
last touch a replay` with `fog 1.0` in `passes per replay`: every fogged replay. The block that
read `0.3` (`0.5 clears taken by the next pass, 0.2 clears skipped, 0.3 depth stores dropped`)
holds the title's menu and the load into stage 6, and its `passes per replay` has `fog 0.3`: the
cut fired at every fogged replay there too; the rest of the replays were menu pictures and
pictures shown again with no fog pass and no SCENE depth after its last touch. In that F12
frame the fog is list 4 command 50 and the commands between it and the depth's last touch are one
untextured screen sprite and 65 VU draws on SCENE with its depth, all of them image-textured, no
DATE: the fog's pass is the one taken. Only the title block before it (stage 1: `fog 0.3`, `0.2`
dropped) leaves a third of the fogged replays' stores kept for a reason the log did not say; the
reasons line below says it from now on.

**Post sprites and the last store.** In a frame with the glow, the glow's `cleanUpFB`
(`ico2/sugipon/src/staticBlur.c`) draws two untextured sprites into SCENE: the first (Z ALWAYS,
no Z write) writes alpha 0 over the picture, the second (Z GEQUAL at Z 1) alpha 192 where nothing
nearer was drawn; the fx plan draws both as the constant fold (the colour the destination's, the
colour mask A alone). The first binds no depth and ends the pass before it; the second, the
depth's last touch, begins a pass of its own on SCENE with its depth, which kept its store with "a
post sprite" before the post sprite's promise and drops it now (one depth store, 13 to 20 MB at
2366x1080). A post sprite that binds no depth (no Z test, no Z write) still ends the pass open on
the depth before it, so it is not taken between the pass's begin and the touch: a pass begun before
it would end there with its store dropped, and the touch after it would load what was not stored.
The aura's DATE sprites (`addWork1ToFBWithZ`'s TEST 0x34000 and the tint's 0x34003, aura modes 1
and 3) bind no depth (Z ALWAYS, no Z write) but made the depth's last touch a post sprite after the
scene's own while DATE counted as a stencil touch on them (where nothing after them reads the
depth); with `planPost` the depth's last touch is the scene's, and the pass holding it drops its
store as on frames without them. The PowerVR phone's three stage 6 F12 frames (aura mode 2)
have no DATE anywhere after the fog: the aura's paste is LERP As (ALPHA 7) at Z ALWAYS without Z
write, binding no depth.

**Why a last store is kept.** `rd__last_store_drop` notes, for each depth, the reason the last
pass begun with it bound before its last touch was done could not drop the store, and
`rd__last_store_replay_end` (from `rd__store_plan_end`) counts it once a depth a replay
(`RdPerfRecord.lastStoreWhy`, rd.h `RD_LAST_WHY_*`): no scan; a setting (MSAA, the exact blend,
GS state as shader data, the pass split, a pass window); a pass begun outside a draw on its colour
and depth (a post sprite's, a clear's, a fold's); the depth cleared, not loaded; a shadow window
open; a command the store plan does not know; and the first command at the pass's start or
before the touch the walk may end it at: a DATE draw, a draw reading its own target, a depth or a
target not ready, COLCLAMP 0's wrap, a post sprite, the fog with a probe, an edge read or not on
the local read (or not at the pass's start), a draw on another target, a clear, a copy or another
action. A depth whose last touch's pass dropped its store, or whose store the plan keeps past the
replay, is not counted.

**The lines.**

      rd: pass cut: a clear carried past a source's barrier into the next pass on its target: on (a tile-based GPU's default; [dev] clear_carry = off draws it as before)
      rd: pass cut: a clear nothing reads before it is cleared again not drawn: on (...)
      rd: pass cut: the depth not stored by the pass holding its last touch: on (...)
      rd: pass cut: DISPLAY's clear drawn as the load of its next pass, not a pass of its own (reported once)
      rd: pass cut: AURA_WORK's clear not drawn (frame's command N: nothing reads it before it is cleared again; the sprite after it took its colour) (K so far)
      rd: pass cut: a pass whose depth store was dropped at the last touch ended at command N, before the touch at command T was done: ... the cut is off for the rest of the run ([dev] last_store) (K so far)
      rd: pass cut: a post sprite's own pass (SCENE's depth, command K) holds the depth's last touch: its store dropped (reported once)
      rd: store plan: a post sprite under DATE (list L command I) tests the destination alpha in its shader, not through the stencil: DATE is no touch of its depth (reported once)
      window: ...; passes cut: C clears taken by the next pass, S clears skipped, D depth stores dropped at the last touch a replay ([dev] clear_carry, clear_skip, last_store); K last stores kept a replay (A a DATE draw, B a post sprite, ...)

The skip's line is the first 8, then every 100th; the guard's the same. The 10 s `stores:` clause
counts the last store's drops among the depth stores dropped. The replay tool's `--stats` prints
`pass cut: clear carry on|off: C clears taken by the next pass; clear skip on|off: S clears
skipped; last store on|off: D depth stores dropped at the last touch; K last stores kept (A a DATE
draw, ...)` (`RdPerfRecord.clearsCarried`, `clearsSkipped`, `storeLastDropped`, `lastStoreWhy`). The
kept clause, in the 10 s line and the tool's, names only the reasons that held and is left out
when none did.

**Not cut: the reduction into the present.** The present (`rd__present_record`,
`port/render/rd_present.c`) is not a copy of DISPLAY at its own pixels on the phone, so the
reduction cannot draw the swapchain image in its place with the same bytes: under Full pixel
DISPLAY holds `RD_FULL_PIXEL_GUARD` texels more at each side than the exact width
(`rd__target_scale_of`, `port/render/rd_core.c`), 2366 texels for the 2364-pixel window, and the box
blit leaves them out (`sourceCrop`), so the window's pixel x is DISPLAY's texel x + 1. Drawing the
reduction one pixel to the left needs another viewport, and the GPU's viewport transform rounds
`x + w / 2 + ndc * w / 2` in floating point with other operands, which is not the same position to
the bit. Two attachments in one pass (DISPLAY and the swapchain) share their pixel coordinates, so
they cannot hold the shift either. The present's pass also draws the deferred text, the overlay and
the touch controls, flips the picture for the mirror mode, and its output is BGRA or another
swapchain format the reduction's pipelines are not made for. The clear carry takes the reduction's
own clear pass instead.

**The tests.** `rd_pass_cut` (`port/render/test/rd_pass_cut_test.c`, lavapipe, under the poison): the
carry on frames built there (one pass fewer, the same bytes), the skip's decision and its lazy clear
(drawn on a read, at a later replay that draws on the target first, forgotten after one that clears
it), the last store dropped and kept where a command the cut does not take lies between, with the
DATE frame's reason counted and the others' none, a draw reading a target made readable by the
pass's first draw kept in the pass (the store dropped there, the guard not tripped), and the pass
area's reasons (its fourth cell).
`rd_pass_cut_ab` replays committed fixtures of the corpus's and the phone's frames
(`test/fixtures/lists/pass_cut.txt`) with every cut off, each alone and all on: every target and the present byte for byte, the passes fewer by the
clears carried and skipped, the depth stores dropped more by those at the last touch, each cut
cutting something on the phone's frames ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

## DATE's passes without the depth

On the devices without an in-pass read (the profile's `DATE snapshot`: Arm, Qualcomm, Apple, the
desktop's OpenGL) each DATE draw whose target's alpha was written since the last snapshot ends the
open pass for the R8 copy of the alpha's MSB (`port/render/rd_date_cut.c` (`rd__date_snapshot`),
[RENDER.md](RENDER.md#the-replay)) and begins the target's pass again. The shadow's three
composites (`Shadow.c`, list 3: full-frame sprites on SCENE under DATE DATM 0, ZTST ALWAYS, Z write
off, each writing the alpha the next one tests) make that three times a picture, and each pass after
a snapshot attached SCENE's depth and stencil, loaded and stored them, though no draw in the first
two passes tests or writes them: issue 179's Mali-G52 log, "list 3 ... 6.0 passes, colour 5.9/5.9
MB, depth 6.7/6.7 MB loaded/stored" at 912 x 512; issue 123's Adreno 740, 33.2 MB of depth and
stencil each way in list 3 at 3x.

**The rule** (`port/render/rd_date_cut.h`, `rd_date_cut_step`). The store plan's walk
(`rd__store_plan_scan`) reads every command under its state before the replay. A run opens at a
screen-prim DATE draw that neither tests the depth (ZTE off or ZTST ALWAYS) nor writes it, takes no
PRIM.AA1, samples no depth view, is not COLCLAMP 0's draw, on a target with a depth. It is
depth-free when it ends at a command that ends the pass for certain: a draw on another colour target
(its own pass), or a DATE draw on the run's target after a draw of the run wrote alpha (its snapshot
is retaken: the write serial moved). Inside it only such depth-free screen prims on the target,
state commands and commands that draw nothing (a NOP, a folded fade, the deferred text) may come.
Anything else (a copy, a clear, a post sprite, the fog, a shadow command, a VU draw on the target, a
draw that uses the depth) ends the run undecided, and its passes keep the depth. The replay's end
closes a run. On the composites: the first two runs are depth-free, the third goes on into list
4's mesh draws and keeps its depth. A DATE draw that shares the snapshot before it
(one DATE set-up for the shadow composites, [RENDER_POST.md](RENDER_POST.md#one-date-set-up-for-the-shadow-composites):
`RdDateCutCmd.shared`, marked by `rd_date_one.c`'s scan, which the store plan's walk runs before
this one) ends no pass and stays in the run: with the second and third composites shared, the run
from the first goes on into list 4's draws, undecided, and the three composites draw in list 4's
pass with the depth (no pass is begun without it there; the integer-scale twins drew the same
bytes). `rd_date_cut_ab` pins `ICO_RD_DATE_ONE=0`.

**The walk** (`rd__date_cut_depth`, from `rd_replay.c` `prepareDrawEx` after the DATE snapshot).
A draw of a depth-free run gets no depth target (`DrawSetup.tdId` 0, `depthFmt`
`RHI_FMT_UNKNOWN`) when its pass begins there (the snapshot ended the pass, or the open pass is on
another target) or the open pass on its target has no depth; `bindDrawEx` then begins its pass with
the colour alone, as for any target without a depth. Not taken (the draw keeps its depth): DATE
through the stencil bit or the shader's read, an MSAA epoch wanted, the exact blend, an open shadow
window on the depth (`rd__stencil_live`), a pass open on the target with its depth (the draw joins
it), a fractional scale (`rd_date_cut_scale_ok`: whole texels a GS pixel only; at the PowerVR
phone's Resolution Auto, 2.79 x 2.41 on its F12 frame, lavapipe drew the second composite one level
apart at four texels with the depth attached and without it, with every other cut's switch and the
store plan's poison off alike: the two pipelines' code for the same shader rounds the above-1x
sample apart on a tie; 1x, 2x and 3x were byte-equal on every dump). The store plan is not changed: a DATE draw still counts as a touch of the depth, so every pass
that keeps its depth loads and stores it as with the cut off (list 0's pass, whose stencil the
shadow count reads, and every later reader).

**The same bytes.** The depth and stencil are not attached, so the pass neither reads nor writes
them, and their memory holds what the last pass that stored them left, which is what a load and a
store with nothing touching them in between leave (the passes before the run keep their stores: a
later pass's touch keeps them). The colour is the draw's with the depth attached: its key with the
depth has the test ALWAYS and the write off, which is what `rd__plan_screen_draw_ex` gives without
one; the FrameCB's Z scale does not depend on the depth target (every target's `zFormat` is
`RD_ZFMT_32`, checked per draw). A draw that needs the depth while such a pass is open begins a pass
of its own with it (the pass's depth differs in `bindDrawEx`): a wrong prediction costs a pass,
never a byte (counted, "begun again").

**Why it cannot bring back a device loss** (issues 179, 211, 123). It takes an attachment off passes
that exist; it adds no pass, barrier, copy or wait, and no kind of pass the drivers have not run: a
colour-only pass on SCENE is what every post sprite without a Z test begins (`rd_fx_plan.c`,
`doBlurSpriteDraw`). The depth stays in its layout, untouched, between the passes that use it (one
transition fewer, none added). Its pipelines are the screen family's no-depth keys, made at start
beside every key with the depth (`rd__enumerate_reachable_screen` plans each state with and without
a depth target; `rd_date_cut_test` checks every pair, `rd_date_cut_ab` runs `--keys` on the dumps),
so none is made during play.

**What it saves.** Two passes a picture without SCENE's depth and stencil: about 2.2 MB loaded and
2.2 MB stored each at the Mali-G52's 912 x 512 (9 MB a picture), 11 MB each way each at the Adreno
740's 3x (44 MB a picture, about 0.9 ms by that device's 0.02 ms a MB); the passes and the snapshots
stay as they are.

**The snapshots.** `rd__date_snapshot` (the copy itself, moved out of `rd_replay.c`, the same
commands) counts each snapshot by why it was taken: the first of the replay, another target, an
alpha write since, an area not held, the copy used elsewhere, or reused. In every frame looked at
(the Mali's F12 frame and its 07:01:37 slow-scene capture, the Pixel's frame, the main gate's) the
three composites each write alpha over the whole frame (912 x 512 GS pixels on the Mali's), so each
later one is retaken for an alpha write since: an area-aware retake would reuse none of them, and
none is built.

**The log.** Once: `rd: DATE cut: on: ...` (or why off) and `rd: DATE cut: SCENE's pass after a DATE
snapshot begun without its depth (frame F, list L) ...`; a draw that needed the depth after such a
pass, the first 8 then every 100th. The 10 s `window: per replay` line's clause after `stores:`:
`; DATE: P passes a replay begun without the depth their draws never touch (up to M MB of depth and
stencil loads and as many stores not asked), A begun again with it; snapshots S a replay taken (the
first .., another target .., an alpha write since .., an area not held .., the copy used elsewhere
..), R reused`. `rd_replay_tool --stats`: `stats: DATE cut on|off: ...`.

**The tests.** `rd_date_cut` (`port/render/test/rd_date_cut_test.c`): the rule on made-up commands,
the start-up set's pairs, and on lavapipe a frame in the composites' shape and two variants (a Z
GEQUAL draw after the third composite in its pass, one between the first two) with the cut off and
on: SCENE byte for byte under the store plan's poison, the scan's runs by ordinal, a pass without
the depth a run, the same passes, snapshots and store-plan drops, the depth and stencil bytes asked
lower, the reasons, the 10 s text.
`rd_date_cut_ab` and `rd_date_cut_ab_gl` replay the fixtures of
`port/render/test/fixtures/lists/date_cut.txt` (the Mali's frames and a slow-scene capture, the
Pixel's frame; [TESTING_FIXTURES.md](TESTING_FIXTURES.md))
with the cut off and on at the Mali's, the Adreno's and the PowerVR phone's settings without the
in-pass read, and on OpenGL ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)). `ICO_RD_DATE_CUT=0` or
`1` is the tests' switch ([TESTING.md](TESTING.md)); there is no setting.

## The stencil outside the shadow window

Every target depth is `RHI_FMT_D32F_S8` (`port/render/rd_core.c`), and a tile-based GPU reads and
writes both aspects of a loaded and stored attachment: 4 bytes of depth and 1 of stencil a texel
(`port/rhi/rhi_traffic.c` charges them apart). The stencil's bits 0-5 hold the shadow count from
its reset to its resolve, bit 6 is DATE's, made again in each pass that tests it
(`rd__replay_date_take` writes 0 into it over its area first, then 1 where the alpha's MSB is set;
the tests read it under mask 0x40 alone), and bit 7 marks the shadow tiles' dead tiles, written and
read inside one composite's own pass ([RENDER_POST.md](RENDER_POST.md#the-shadow-tiles)). Outside the shadow window
(`RdStencilWindow`, `port/render/rd_shadow.c`) nothing reads what a pass loads or stores of it:
`rd__stencil_ops` loads it with the depth and stores it only while the window is open on that depth.

**Why every pass kept it.** The renderer once sampled SCENE's depth in place everywhere and loaded
and stored the stencil inside the window only. A Galaxy A36 (Adreno 710) then drew the fog at full
strength on near geometry: the depth read as far. Commit a54e2f896 made the fog read a copy of the depth on every
tile-based GPU and on D24S8, and made every pass load and store the stencil with the depth
(`g_rd.depthCopy`, later set by `rd__set_fog_path` on every path but the in-place one). The two
changes shipped together; which of them the Adreno needed was never measured. The fog's local read
(`RD_FOG_LOCAL`) came later and set `depthCopy` too, so on the PowerVR phone list 3's pass (after the
shadow count) loads and stores SCENE's 2364 x 1080 stencil, 2.4 MB each way, that nothing reads.
The crack fill still samples SCENE's depth in place (`rd_crack_fill.c` `fillTake`,
`RHI_STATE_DEPTH_READ`) right after such a pass: the Adreno 710's sequence.

**The decision** (`rd__stencil_cut_forced`, `port/render/rd_stencil_selftest.c`; made again at each
`rd__set_fog_path`), read by `rd__stencil_ops_packed` and the shadow reset's own pass:

| The fog's depth path | The stencil |
| --- | --- |
| in place (the desktop) | inside the window only (never forced there) |
| copy, buffer | with the depth on every pass, as a54e2f896 has it |
| local read, the PowerVR class (`rd__profile_powervr`), its self-test passed | inside the window only |
| local read on OpenGL ES, any class (the Adreno 640's among them), its self-test passed | inside the window only |
| local read, any other class (every Adreno class first on Vulkan), before the self-test or after a failed one | with the depth on every pass |

No setting; `ICO_RD_STENCIL_PACKED=1` (with the depth everywhere) or `=0` (inside the window only,
whatever the class and path; the self-test still runs where the renderer runs its self-tests) are
the tests' switch ([TESTING.md](TESTING.md)).

**OpenGL ES.** OpenGL has no read-only depth attachment and no store op NONE. On the Pixel 4 XL's
title (late phase, 34k triangles a picture) the Vulkan run's list 3 pass was the fog's read-only
pass: depth loaded, never stored, the stencil neither loaded nor stored (33.9 MB loaded, 17.2 MB
stored for list 3 by the 10 s ranked line). OpenGL ES's local path draws the same list in a pass
that loads and stores depth and stencil (38.1 MB each way; the draw clock's `c L/S d L/S s L/S`
at 3042 x 1440). The stencil part of that, 4.4 MB each way, is what this cut takes: on OpenGL ES
the local path takes it on any class where the self-test passes (`scEs`), and
`ICO_RD_STENCIL_PACKED=1` is the A/B's switch back. The depth's store stays (the crack fill reads
the depth after the pass, and OpenGL can only invalidate it, which leaves it undefined).
`rd_gles_stencil_cut_ab` replays the title on llvmpipe's OpenGL ES as the Qualcomm class with the
store plan's poison: every target the same bytes as without the cut, and stencil stores and loads
left out (its `--stats` line); with `ICO_GL_FAKE_DRAW_CLOCK=1` the list 3 pass reads
`s D/D` there.

**The self-test** (`rd__stencil_cut_selftest`, from `rd_fog_selftest` once a renderer, after the
fog's path is chosen and the other self-tests; nothing runs where the class or the path keeps the
stencil with the depth). A frame of its own on SCENE and WORK2 at their real size, replayed with
the stencil forced and with the cut, MSAA held off, its fogs reading the exact table entry and the
depth sampled in place (`g_rd.depthCopy` held off for the two replays, as the crack fill samples
it): list 0 clears SCENE and Z-writes two sprites (GS Z index 200 on the left half, 60 on the
right: the pass stores the depth and, with the cut, not the stencil); list 3 clears WORK2 and fogs
it from SCENE's depth view (the in-place read, `RHI_STATE_DEPTH_READ`, a pass of WORK2's colour
alone); list 5 draws a sprite at index 130 over SCENE under ZTST GEQUAL without a Z write (a new
pass: the depth loaded, with the cut the stencil neither loaded nor stored; drawn on the right
half only); list 6 fogs SCENE in that pass (the local read). Eight texels, a quarter in from each
corner of SCENE and of WORK2, must be the GS arithmetic of the fog over what the pattern gives
there (within the fog self-test's 2 LSB) and the cut's replay the forced one's byte for byte. A
depth read as far shows as the table's entry 0 and the GEQUAL sprite over the left half. A failure
keeps the stencil with the depth (`profile: stencil outside the shadow window off (self-test)`;
the profile's own flags are `RdProfile` fields, this one lives in its file).

**The store plan agrees.** The plan drops a depth's load and store together with its stencil's
after the depth's last touch (`rd__store_plan_pass`), and keeps both while a window is open
(`RD_STORE_WHY_STENCIL`); the decision only changes the passes the plan keeps whose stencil is not
live, which then keep the depth's load and store and leave the stencil's. The window's own passes
are untouched: the reset (its own pass, or the shadow merge's armed pass, whose stencil store the
arm asks after the plan), the volumes' pass and the resolve's load and store the stencil, as
before.

**The same bytes.** No draw outside the window reads a stencil bit a pass before it wrote: the
count's bits are cleared at the reset and read before the resolve's pass ends; DATE's bit is
written over its area in the pass that tests it; bit 7 (the shadow tiles) is cleared and written in
the pass that tests it too. The depth's own ops do not
change. So no `DIVERGENCES.md` row: the picture is the same bytes on every device and backend.

**The counters and the log.** `rd__stencil_cut_pass` (after the store plan, the pass area and the
merge's arm, in `beginPass`; also the new targets' clears and the wrap accumulator's pass) counts the
passes whose depth store was asked and its stencil's not, and those whose depth load was asked and
its stencil's not outside a window (`RdPerfRecord.stencilCutStores`, `stencilCutLoads` and their
texels); under `ICO_RD_STORE_POISON=1` such a stencil load clears to 0x5A instead (after the area and
the arm read the ops, so neither changes). Once at start, one of
`rd: stencil: loaded and stored inside the shadow window only (self-test ok); ...`,
`rd: stencil: loaded and stored inside the shadow window only (the fog reads the depth in place, ...)`
or `rd: stencil: loaded and stored with the depth (<why>)`; a later change of path that changes it,
`rd: stencil: now loaded and stored ...` (the first 8, then every 100th). The 10 s `window: per
replay` line, after `stores:`, where the cut is on (the PowerVR phone after its self-test, the
tests' `=0`; not on the desktop's in-place path, which never asked): `; stencil: S stores and L
loads a replay not asked with the depth's (X/Y MB), loaded and stored inside the shadow window
only`. `rd_replay_tool --stats`:
`stats: stencil <words>: N stores and L loads not asked with the depth's (X MB stored, Y MB loaded)`.

**What it saves** (by the traffic model, not measured on the phone): at the PowerVR phone's 2364 x
1080, 2.4 MB of stencil stored and 2.4 MB loaded a pass that keeps its depth outside the window
(list 3's pass and those after it with the depth: the plan's survivors); the Pixel's v3677 frame
had 3 passes with a depth, one of them the window's.

**The tests.** `rd_stencil_selftest` and `rd_stencil_selftest_poison`
(`port/render/test/rd_stencil_selftest_test.c`, lavapipe on the local path with
`ICO_RD_STENCIL_PACKED=0`, the second under the poison): the 10 s and `--stats` words, the self-test
passed, the stencil not forced, the counters, the decision by path and switch on the desktop class.
`rd_stencil_ab` replays the fixtures of `lists/stencil.txt` with `ICO_RD_STENCIL_PACKED=1` and `=0` at the
PowerVR phone's profile and the Mali's under the poison: every target byte for byte, the same draws,
passes and colour MB, the depth and stencil MB stored and loaded lower by exactly what the stats
name ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## The shadows over the volumes' box

Shadow.c counts the volumes into the stencil of SCENE's depth, resolves the count into the count
target at the GS size, blurs it through SHADOW0, 1 and 2 (2:1 sprites, each over its whole level)
and composites the three levels into SCENE with three full-frame sprites (ATST GREATER 0, AFAIL
KEEP, Z write off, MODULATE, TCC 1, DATE). On the Pixel's v3677 frame (`--list`) the volumes are
seven strips; on the cage room's v4287 frame SHADOW0's alpha is above 0 over x 49-237, y 80-255 of 424 x 256,
about 31 % of it. Outside the volumes' box every one of those reads zero, so the count's one draw
and the composites are drawn over the box only (`port/render/rd_shadow_box.c`, header comment):
The box is on by default, byte for byte; on the owner's Pixel it gave nothing measurable at the bridge or in the cage room
(the volumes' box is nearly the whole picture there; see [The shadow tiles](RENDER_POST.md#the-shadow-tiles), off).

- **The count.** The stencil's bits 0-5 are cleared at the reset (the reset's own pass, a pass's
  clear load over the whole depth, or the merged pass's clear; the pass area never takes a pass
  that clears the stencil) and written only by the volumes' INCR/DECR pipelines, inside their
  triangles; DATE's bit 6 is masked off by the count (`shadow_count_ps`, `& 0x3F`). So outside the
  triangles the one draw's average is +0.0 and the count's texel is (0, 0, 0, 0). The box is the
  strips' own 12.4 vertices (`rd__shadow_box_strip_v` / `_f` in `doShadowStripIn`, clamped as
  `convVtx` clamps them, relative to XYOFFSET), 4 GS pixels wider each side (the half-line offset,
  the texel centres, the temporal jitter and the reduction's straddling texels stay under 3.5 at a
  scale of 1 or more). The one draw (`rd__shadow_one_draw`) then clears its colour to 0 at the
  pass's load and scissors its draw to the box (an empty box: the clear alone).
- **The levels** are drawn whole: a level texel whose bilinear taps are all (0, 0, 0, 0) is (0, 0,
  0, 0) under MODULATE or DECAL with TCC 1, no blend, FBA 0, all four channels written, and the
  sprite covers its whole level at scale 1, so nothing older stays. Their box is the source's
  through the sprite's UV map (below).
- **The composites.** A fragment whose taps all hold alpha 0 has As 0 and fails its alpha test,
  which keeps the destination. Each composite is scissored to its box (texels, `rd__gs_rect_texels`)
  and its DATE area (the stencil bit's setup or the R8 snapshot, `prepareDrawEx`'s area) is
  shrunk to it. One with nothing left to draw because its level's box is empty is skipped whole,
  its DATE snapshot or set-up with it (the empty composites,
  [RENDER_POST.md](RENDER_POST.md#one-date-set-up-for-the-shadow-composites): the write serial
  moved, so the next DATE draw takes its own set-up; the DATE cut's predicted pass ends then come
  at the next composite's retake, never a byte); one that empties against the draw's scissor still
  takes its DATE snapshot and moves the write serial as the whole draw did.

**The map** (`rd_sb_map_sprite`, `rd_sb_map_axis`): a destination pixel may take a texel of the
source's box only where its UV comes within 3 source texels of it (bilinear taps reach one texel,
the B-spline two, the above-1x snap a GS pixel); the inverse of the sprite's UV map over that range,
2 pixels wider, inside the sprite. A clamped axis whose box reaches an edge takes every UV past it
(the level 0 of v3677 reads rows 0.25 to 512.25 of a 448-row count); a repeated axis that reaches an
edge, or whose UVs leave the texture, takes every copy of the box a whole number of texture sizes
away that its UVs reach (under REPEAT the texel at u is the one at u minus that many sizes; the
margin covers the filter's reach on each copy as on an unwrapped axis), each mapped as above, and
their hull; more than 8 copies, the whole axis. Before, that axis was taken whole, and since the
game's first level reads the count's rows past its size under REPEAT, every composite of the
maintainer's 244 dumps with a shadow was drawn over the whole picture (the Pixel 4 XL's log: "100 %
of their picture" in 51 of 56 blocks); the copies' hull leaves them 46 % of it on average, 32 % the
median, the volumes' own box 25 % (a model of the map over the dumps' list 3; the volumes' box
itself is their vertices' extent, already the bound of their triangles). The replayed vertices are the ones mapped
(after the keep frame's hold and the Full pixel extension).

**The triangles clipped to the picture** (`rd_sb_extent_add_tri`, `rd__shadow_box_clip_mode`). A
volume's triangle can reach far past the picture (one from a light low to the side, or a strip whole
past an edge), and its vertices then take the count's box to that edge although nothing of it is
drawn there. With the clip on, each triangle of `rd__shadow_box_strip_v` / `_f` is clipped to the
target 4 GS pixels wider each side (in double, from its clamped 12.4 vertices) and the corners of
its part inside, rounded outward to whole sixteenths, make the extent; a triangle wholly outside adds
nothing. A triangle's pixels inside the target lie inside its clipped part, so the stencil outside
that extent is the reset's 0 as before: the same bytes, a box never larger. On the Pixel 4 XL's
fixed frames (a model of the box over the dumps' list 3) the hall's statue frame goes from 68.4 % of
the picture to 28.5 %, the title's dark picture from 100 % to 80.8 %, the lamps picture with a
volume from 87.9 % to 79.8 %; the frames whose volumes stay inside are unchanged (the volumes'
footprints themselves cover 48 to 60 % of the dear frames' pictures, so no box from the CPU's data
alone goes much lower there). On in a release candidate (`RD_SB_CLIP_DEFAULT`), off in a release;
`ICO_RD_SHADOW_CLIP=0|1|sabotage` ([TESTING.md](TESTING.md)); the rc bench's row "the shadow
count's box from the volumes' vertices (not their triangles clipped to the picture)" draws the other
way. The 10 s clause after the box's: `; triangles clipped: N of M counts' boxes smaller than the
vertices' (P % of their GS pixels)`; once: `rd: shadow box: the count's box from the volumes'
triangles clipped to the picture, A of the vertices' B GS pixels (...), frame F (the same bytes;
reported once)`; `--stats`: `stats: shadow clip on|off|sabotage: the last count's box A GS pixels,
the volumes' vertices' B`. Tests: `rd_shadow_box` (the clip's cases), `rd_shadow_clip_ab` and
`rd_shadow_clip_sabotage` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

**Which commands are what** (`rd__shadow_box_scan_cmd`, in the store plan's walk, by its
ordinals): a resolve makes its colour target a source; a screen sprite textured from a source (its
RGBA view, RGBA32 texels) in the level's form that covers its whole target at scale 1 makes that
target a source; one in the composite's form is a composite; any other draw on a source's target,
a clear of it, a reset or strip on it, and any command the scan does not take apart (a copy, a post
sprite, an exact blend) end it. At replay a source holds its box only where its producer drew this
replay at the ordinal the scan named.

**Drawn whole, counted with why** (`RdPerfRecord.shadowBoxWhy`): the count by the seven draws (the
box is the one draw's), the count in the MSAA epoch, no reset this replay or strips of another
size or a scale under 1, the chain broken (a source written since or not drawn), the draw's form
(an alpha test that passes 0, TCC 0, a texture function other than MODULATE or DECAL, a Z write,
STQ, not a sprite, the frame camera or its ST shift, the mirrored UI, AA1). `ICO_RD_SHADOW_BOX=0`
draws everything whole ([TESTING.md](TESTING.md)); there is no setting.

**The same bytes, no new GPU work.** A clear load op on the one draw's colour and narrower
scissors; the passes, the draws and the pipelines are the same. No `DIVERGENCES.md` row.

**The log.** Once: `rd: shadow box: on: the shadow count and its composites drawn over the volumes'
box (the first: command N, GS pixels x0..x1 x y0..y1 of WxH); the same bytes`; a count or composite
drawn whole: `rd: shadow box: drawn whole: <why> (command N; ...)`, the first 8 then every 100th.
The 10 s `window: per replay` line: `; shadow box: C counts and D composites a replay over the
volumes' box (B % of their picture), K whole (<why> n, ...)`. `rd_replay_tool --stats`: `stats:
shadow box on|off: C counts and D composites over the volumes' box (E with nothing to draw; X of Y
texels), K whole (...)`.

**The tests.** `rd_shadow_box` (`port/render/test/rd_shadow_box_test.c`, CPU): the count's box,
the axis map (level 0 of v3677, a clamped edge, a repeated edge, a box no UV reaches, a constant UV,
a flipped sprite), a level's cover, a composite's box and the UV offset, the 10 s and `--stats`
words. `rd_shadow_box_ab` / `_gl` replay the fixtures of `port/render/test/fixtures/lists/shadow_box.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)) with `ICO_RD_SHADOW_BOX=0`
and `1` at the PowerVR phone's profile, the Mali's, the B-spline at 2x and MSAA 4x, and on OpenGL:
every target byte for byte ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)). The shadow
count's own self-test (`rd_shadow_selftest`) compares the one draw, now over its box, with the
seven draws byte for byte on the device at start.

## The shadows over the volumes' rectangles

The box above is one rectangle: the hull of every volume triangle's part inside the picture, and
through the levels the hull of the box's copies under REPEAT. Where the casters stand apart, or a
box reaches an edge of a repeated level, the box is most or all of the picture while the casters'
own boxes are a part of it. `port/render/rd_shadow_rects.c` (header comment in
`rd_shadow_rects.h`) keeps the same boxes one a triangle and one a copy, and draws the count and
each composite once a rectangle, scissored to it:

- **The count.** Each volume triangle's clipped extent, 4 GS pixels wider each side (its own count
  box, `rd_sb_count_box`), is marked on a grid of 8 x 8 GS-pixel tiles; the marked tiles become at
  most 8 disjoint bands (`rd_srect_bands`: runs of tile rows, or of tile columns, each band one span,
  the hull of its rows' marks, chosen by dynamic programming for the fewest pixels), cut to the box.
  The one draw is drawn once a band in its pass; the pass's clear writes the rest.
- **The levels** are drawn whole as before; each keeps its rectangles: each of its source's through
  the level's sprite (`rd_sb_map_axis_n`, `rd_sb_map_sprite_n`: one interval a copy of a repeated
  axis, not their hull), at most 64, else their hull (the level's box).
- **The composites.** Each of the level's rectangles through the composite's sprite, marked on the
  destination's tiles, as at most 8 disjoint bands cut to the box; in texels (`rd_srect_texels`) an
  edge two bands share is split at the texels' centres (each texel in one band), every other edge
  rounds outward as `rd__gs_rect_texels`; each cut to the draw's scissor. The composite's run is
  drawn once a band, its scissor set to it (the same vertices, pipeline and bindings; the two-pass
  fallback's alpha pass likewise after its colour pass). A run with rectangles joins no other.

**The same bytes.** The box's argument holds rectangle by rectangle: a count texel outside every
triangle's box reads only the reset's stencil and is (0, 0, 0, 0), which the clear writes; a level
texel whose taps all fall outside every source rectangle's copies (with the 3-texel margin) is (0,
0, 0, 0); a composite pixel there reads alpha 0 only, fails its alpha test and keeps the
destination, whatever DATE holds. The bands cover every marked tile and share no pixel, so every
pixel that may change is drawn once (a blended composite drawn twice would not be the same bytes).
The DATE snapshot or stencil set-up keeps the box: a composite reads it only where it draws.

**What it adds.** No pass, no shader, no instancing, no readback: the count's draw and each
composite's become at most 8 scissored draws of the same vertices (3 vertices for the count, 6 for
a composite's sprite), at most 28 draws more a picture (7 for the count, 7 for each of the three composites); on the CPU a box and a grid mark a volume
triangle and a dynamic programme over at most 512 tile lines a count and a composite.

**What it can cut, on the Pixel 4 XL's worst frames** (a model of the design over the dumps' list
3: the triangles' boxes, the bands, the levels' sprites with their margins; the composites'
first, second and third, in % of the picture):

| frame | count: box, rectangles | composites: box | composites: rectangles |
|---|---|---|---|
| the title's worst and a slow second | 100, 100 | 100, 100, 100 | 100, 100, 100 |
| stage 40's worst | 94, 92 | 100, 100, 100 | 100, 100, 100 |
| stage 43's worst | 64, 56 | 100, 100, 100 | 99, 88, 78 |
| stage 45's worst | 78, 35 | 100, 100, 100 | 89, 65, 55 |
| stage 42's worst | 10, 3 | 32, 21, 15 | 30, 16, 10 |

On the title the volumes' triangles cover the whole picture (their footprint 98 to 100 %), so no
rectangle from the CPU's data cuts there; the shadow that shows is 50 % of it there, 28 % on stage
40's, 12 % on stage 43's, 2 % on stage 45's (the depth model).

**Where.** Every backend; the count by the one draw at a scale of 1 or more, the composites the box
takes drawn as a run (not the shadow tiles' forms, not a draw split into its passes, not the MSAA
epoch). On in a release and a release candidate alike where its start-up self-test passed
(`RD_SHADOW_RECTS_DEFAULT`; the owner's ruling for lamps of 2026-12-12, "ship what is proven"), its
verdict kept between starts once per key ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-five-exact-units-on-in-a-release)),
off after a lost start; `ICO_RD_SHADOW_RECTS=0|1|sabotage`
([TESTING.md](TESTING.md)); no setting. The rc bench's row "the shadow count and composites over
the volumes' box (not once a rectangle of the volumes' own boxes)" draws the box.

**The self-test** (start-up check "shadow rects", last): the shadow tiles' frame with two casters at
opposite corners (the count, SHADOW0, one composite under DATE) at SCENE's size, replayed with the
rectangles off and on, SCENE byte for byte, the count and the composite over rectangles of fewer
texels than their box; the sabotage leaves each composite's largest rectangle out and must be
refused. It makes nothing on the device.

**The log.** `rd: shadow rects: asked, held until its start-up self-test passes (...)`; `rd: shadow
rects: on (self-test passed: SCENE the same bytes over N texels, C counts over A of their box's B
texels, D composites over E of F)` or `off for the run (self-test ...)`; once: `rd: shadow rects:
the first composite over its rectangles (command N, frame F, R rectangles, A of the box's B
texels)`; once a reason: `rd: shadow rects: a composite drawn over its box: <why> (...)`. The 10 s
line: `window: shadow rects: C counts over P % of their box; D of E shadow composites over their
rectangles (R a composite, Q % of their box's texels, S % of the whole target's) | over the box: <n
why>, ...`. `rd_replay_tool --stats`: `stats: shadow rects on|off (self-test ...): C counts over R
rectangles (A of B texels), D composites over R rectangles (A of B texels, T the targets'), K over
their box`.

**The tests.** `rd_shadow_rects` (CPU: the bands over random grids, their texels at four scales,
the per-copy map against `rd_sb_map_axis`), `rd_shadow_rects_selftest`,
`rd_shadow_rects_selftest_stencil`, `rd_shadow_rects_sabotage`, `rd_shadow_rects_ab`,
`rd_shadow_rects_ab_sabotage` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md),
[TESTING_FIXTURES.md](TESTING_FIXTURES.md)).

## The shadow count by a fixed window

The shadow count's one draw (`shadow_count_ps`, [The shadow count in one draw](#the-shadow-count-in-one-draw))
averages at each GS pixel the table texels of the stencil texels its box covers: two loops over the
box (3.73 x 3.21 stencil texels a GS pixel on the Pixel 4 XL), a branch a texel and one a run of equal
values. On that phone it is list 3's one module with loops (3,553 SPIR-V words, 100 blocks, 42
conditional branches), and its pass measured 1.7 to 3.5 ms on the frames whose volumes' box is most
of the picture against about none where the box is small. `shadow_count_straight3_ps` to
`shadow_count_straight6_ps` (`port/shaders/shadow_count_straight.hlsl`,
`port/render/rd_count_straight.c`) draw the same pass with the same DrawCB and bindings over a fixed
window of N x N stencil texels from the box's first one (N = floor(f) + 2 for the larger scale f,
which no box exceeds: 5 on the Pixel 4 XL, 6 on the PowerVR phone): the stencil by gathers at
constant offsets from one corner, each term's weight its overlap inside the box and +0.0 past it,
each term's table texel loaded. One block, no loop, no branch (the window of 5: 2,558 words, 9
gathers and 25 table loads). The same terms are added in the same order and every extra term is
+0.0, which leaves the sum as it is, so the count holds the same bytes; the unit test
`rd_count_straight` writes both entries out in C and compares every GS pixel at six scales. The
gate: the gathers in force (not the loads), the stencil in the view's red channel, a window for
the scale. The full-size count above the cap of 3 (the levels at the scene's scale) keeps
`shadow_count_ps`.

The start-up check `count straight` (after the fog's, so the shadow count's own check has chosen
its gathers; again at a new SCENE size) makes the window's module and replays the shadow count's
band frame on SCENE three times: `shadow_count_ps`, the window, `shadow_count_ps` again, the count
compared texel for texel. On in a release and a release candidate behind its self-test
(`RD_COUNT_STRAIGHT_DEFAULT`), off for a start after a lost one (`ICO_LOSS_ROW`); `ICO_RD_COUNT_STRAIGHT=0|1|sabotage`
([TESTING.md](TESTING.md)). The rc bench's row "the shadow count by shadow_count_ps (not its fixed
window, ...)" draws the other way. Lines: `rd: count straight: on (self-test passed: N texels of
the count the same as shadow_count_ps's at WxH from TWxTH stencil texels, by
shadow_count_straight5_ps)`, where the check could not run at this SCENE `rd: count straight:
held until a SCENE of another size (self-test not run: no window holds the scale 5.938 x 2.812):
...` (it runs again at the next size), on a failed check `rd: count straight: off for the run
(self-test failed ...)`; once `rd: count straight: the shadow count by
shadow_count_straight5_ps (3.728 x 3.214 stencil texels a GS pixel, 5 x 5 texels a window), frame
F (reported once)`; a reason it kept `shadow_count_ps` once each; the 10 s `window: count straight:
N of M shadow counts by a fixed window (...), K by shadow_count_ps (... off, ... scale, ... form,
... pipeline)`; `--stats`: `stats: count straight on|off (self-test ...): N shadow counts by a
fixed window (...)`. Tests: `rd_count_straight`, `rd_count_straight_ab`,
`rd_count_straight_sabotage` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## The depth copied without its stencil

A depth a pass samples away from its own pass is copied whole first (`rd_core.c`
`rd__depth_copy_take`): the fog's, taken where SCENE's pass is ended anyway (the pass begun after
the shadow window, [The fog inside SCENE's pass](RENDER_POST.md)) or at the fog on the copy path,
the lamps' where the depth cannot be sampled in place, the upscaler's capture. Every reader reads
the copy's depth (`RHI_ASPECT_DEPTH`); none reads its stencil. On the Pixel 4 XL SCENE's depth is
`D32_SFLOAT_S8_UINT` at 3042 x 1440: of each 21.9 MB the copy reads and writes, 4.4 MB is the
stencil. The rc bench's floor rows put the cost there: with every draw left out and every pass and
copy kept (floor D) the GPU took 2.1 to 2.5 ms more than floor C on each frame with a shadow window
and 0.03 to 0.07 ms more on the three without one (the lamps, the effects and the deja vu frames),
while the extra empty passes themselves cost nothing measurable (the driver skips a pass with no
draw in it, so a load or store row with nothing drawn prices nothing).

`port/render/rd_depth_alone.c` makes the copy's texture with `RHI_TEX_DEPTH_ALONE`
([RHI.md](RHI.md)): the Vulkan backend then copies the depth aspect alone (`VkImageCopy`'s aspect
mask `DEPTH` on both sides) and leaves the copy's stencil undefined. The depth's bytes are the
copy's by definition and nothing reads the stencil, so every picture is the same bytes. The other
backends ignore the bit and copy both aspects. The two forms of the copy's texture are kept side by
side (`RdDepthCopy.spare`), so the bench's variants switch between them without making either
again.

The start-up check `depth alone` (the last of the round, after the count's window) clears sixteen
depth and stencil values into a 96 x 40 `D32F_S8` texture, each in a render area of its own,
copies it whole into a twin with both aspects and into one made `RHI_TEX_DEPTH_ALONE`, reads the
three depths back and compares them float for float, and the source against the values cleared;
any difference keeps both aspects for the run. On in a release and a release candidate alike behind
the self-test (`RD_DEPTH_ALONE_DEFAULT`; the owner's ruling for lamps of 2026-12-12), off for a start
after a lost one (`ICO_LOSS_ROW`), Vulkan alone;
`ICO_RD_DEPTH_ALONE=0|1|sabotage` ([TESTING.md](TESTING.md)). The rc bench's exact row "the depth
copies with their stencil (both aspects, not the depth alone)" draws the other way, and the floor
row "floor: SCENE's depth not copied for the fog, the copy the replay before took read (priced)"
prices the copy itself ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-floor)).
Lines: `rd: depth alone: asked, held until its start-up self-test passes (the build's default, on
in a release): ...`; `rd: depth alone: on (self-test passed: 3840 texels of a 96x40 depth, 16 values
cleared in areas of their own, the same in the copy without its stencil as in the one with both
aspects)`; `rd: depth alone: off for the run (self-test failed at texel N, X Y, the copy without the
stencil: ...)`; once `rd: depth alone: a depth copied without its stencil, frame F (rd fog depth;
reported once)`; a reason a copy kept both aspects once each; the 10 s `window: depth alone: N of
M depth copies without their stencil (K with both aspects: ... off, ... not Vulkan, ... its
self-test not passed)`; `--stats`: `stats: depth alone on|off (self-test ...): N of M depth copies
without their stencil`. Tests: `rd_depth_alone`, `rd_depth_alone_ab`, `rd_depth_alone_sabotage`
([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## The DATE snapshot's pass over its area

On DATE's snapshot path (the Arm, Qualcomm and Apple classes: no local read for the stencil path)
a DATE draw whose target's alpha was written since the last snapshot ends SCENE's open pass and
draws the target's alpha MSB into the R8 snapshot (`rd_date_cut.c` `rd__date_snapshot`,
`date_snap_ps`) over `take`, the texels the draw can touch (for a shadow composite its screen area
cut to the volumes' box), under a scissor. The pass was begun over the whole snapshot with its
colour loaded, so a tile-based GPU loaded and stored every tile of the R8 target whatever the
scissor left. The Pixel 4 XL's 10 s lines of 2026-12-03 (Enhanced, frame rate 60) show that cost
does not follow the texels drawn: `DATE snapshot SCENE 889x1068 ... 1.96 ms` to `2.01 ms` in play
and pause (a fifth of the target), `DATE snapshot SCENE 3042x1440 ... 1.70 ms` to `2.39 ms` in the
halls and the opening; in the blocks where it ran once every picture the `DATE snapshots` class
took 1.96 to 2.40 ms a picture, colour 4.2 MB loaded and 4.2 MB stored.

`port/render/rd_date_area.c` begins the same pass with its render area `take`
(`RhiRenderPassDesc.area`) and its colour not loaded (`RHI_LOAD_DONT_CARE`); the draw is unchanged.
**The same bytes, the whole R8 texture:** outside `take` the old pass loaded and stored each texel
unchanged (no fragment lands outside the scissor) and the area pass does not touch it (Vulkan:
load and store operations apply within the render area alone); inside `take` both passes write
every texel (the full-target triangle under the target's viewport covers it; `date_snap_ps` has no
discard), so the old pass's load was overwritten before its store. The readers are unchanged: a
DATE draw reads the snapshot inside `Replay.dateArea` (= `take`) alone and retakes it for an area
it does not hold (`rd__date_retake`), as before.

The start-up check `date area` (the table's last) fills a 96 x 40 RGBA8 source with sixteen alpha
stripes (both sides of 128 and its edges), clears two R8 targets to 128, draws `date_snap_ps` over
61 x 27 texels at 13,7 into one the old way and into the other by the unit's form, reads both back
and compares every texel, and the old one against the values it must hold (255 or 0 by the alpha
MSB inside, 128 outside); any difference keeps the old pass for the run. The sabotage moves the
area one texel right, so `take`'s first column keeps its 128, and the check must refuse. On in a
release and a release candidate alike behind the check (`RD_DATE_AREA_DEFAULT`; the owner's ruling
for lamps of 2026-12-12), off for a start after a lost one (`ICO_LOSS_ROW`), Vulkan alone; `ICO_RD_DATE_AREA=0|1|sabotage` ([TESTING.md](TESTING.md)). The
rc bench's exact row "the DATE snapshot's pass over the whole target, loaded (not over the texels
it takes alone)" draws the other way where the check passed (the shadows' rows). Lines: `rd: date
area: asked, held until its start-up self-test passes (the build's default, on in a release):
...`; `rd:
date area: on (self-test passed: 3840 texels of a 96x40 R8 snapshot the same both ways, 1647 drawn
over 61x27 at 13,7 from 16 alpha stripes)`; `rd: date area: off for the run (self-test failed at
texel N, X Y, ...)`; once `rd: date area: the first DATE snapshot over its area, frame F, WxH at X,Y
of TWxTH (reported once)`; a reason a pass kept the whole target once each; the 10 s `window: date
area: N of M DATE snapshots over their area, not loaded (P of them a part of the target; K over
the whole target, loaded: ... off, ... not Vulkan, ... its self-test not passed); T of U M texels
in the passes' areas`; `--stats`: `stats: date area on|off (self-test ...): N of M DATE snapshots
over their area, P of them a part of the target`. Tests: `rd_date_area`, `rd_date_area_selftest`,
`rd_date_area_sabotage`, `rd_date_area_ab`, `rd_date_area_ab_sabotage`
([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## Lists 4-6's sheets at reduced size

The Pixel 4 XL's rc bench at Enhanced (3040x1440) prices lists 4-6 (the fog in list 4, then the
smoke, spray and particle sheets the VU programs draw over SCENE) as each frame's step from a floor
with list 3 to one with lists 3-6: +5.4 to +15.6 ms on the boat (stage 42) and +7.5 to +13.5 ms on
stage 41, against -0.4 to +2.9 ms in the lamps' rooms. The sheets cover large parts of the picture
several times over, and every layer reads and writes SCENE's 3042x1440 texels.

`rd_sheet_half.c` draws each VU draw of lists 4-6 after list 4's fog that blends into SCENE by a
lerp (`(Cs - Cd) As + Cd`, by FIX or As) or an add (`Cs FIX + Cd`, `Cs As + Cd`) into a target of
SCENE's size over `RD_SHEET_HALF_DIV` (2) each way instead: a reserved slot just below the display
layer's (`RD_SHEET_HALF_SLOT`, out of the temporaries' reach while the unit is asked), BGRA8 with
its own depth. Its colour holds C, what the sheets add, and its alpha T, how much of SCENE shows
through, cleared to C 0 and T 1 at a span's first draw. The draws keep SCENE's shaders and colour
blend (dual-source); their pipelines differ by the target's format alone, whose alpha blend is
`T (1 - f)` for a lerp (source ZERO, destination ONE_MINUS_SRC1_ALPHA: `f` the factor the second
output carries in all four lanes) and `T` for an add, A always written. The 8-bit format keeps the
blender's clamp of the factor and of each step as SCENE has it. The target's depth is SCENE's
reduced at the span's first draw (`depth_down_ps`, the farthest of each 2x2 block). Before anything
else touches SCENE (any other action, a refused draw, the end of list 6) the target is composited:
`SCENE' = SCENE T + C`, sampled bilinear (`blit_copy_ps` under the `Cd*A + Cs` single-output colour
pass: source ONE, destination SRC_ALPHA, RGB written).

What changes in the picture: the sheets at a quarter of the texels (soft edges on smoke and spray,
most where they meet solid edges: a sheet behind an edge shows over up to one reduced texel of it,
the farthest depth of the block deciding), SCENE's alpha under the sheets not written (the GS
stores As where a sheet lands; the glow's mask in list 7 reads SCENE's alpha), and each layer's
clamp and 8-bit rounding taken on C and T apart. The host A/B prints the measure (the largest level
difference over R, G and B of the presented picture and its pixels over 2 levels,
`tools/png_level_diff.py`); no bound is held on it.

Refused, drawn into SCENE as before with the sheets so far composited first, and counted by
reason: not SCENE (or another depth), DATE, a Z write, blending off, a blend other than a lerp or
an add (the subtractive forms, `Cd FIX + Cs`, the Ad forms), a colour mask without RGB, a texture
that is a target, a destination read (the exact blend, GS state as shader data), no dual-source
blending (Mali and every device on the `_nodual` entries keep their single passes), MSAA, the
temporal upscaler's jitter. The store plan leaves the target's depth, and SCENE's in the passes
begun up to the end of list 6, loaded and stored while the unit is on (the reduced depth reads
SCENE's where the plan saw a pass go on).

Off in every build (`RD_SHEET_HALF_DEFAULT` 0). The owner allows a reduced-size form only where
its picture stays within 2 levels everywhere, and this one does not: the host A/B (`rd_replay_tool`
at `--enhanced --resolution 3040x1440 --full-height --present 3040x1440`,
`ICO_RD_SHEET_HALF=1` against `=0`, `tools/png_level_diff.py`) measured the largest level
difference at 112 (fx-phone-2381, 0.185 % of the pixels over 2 levels), 43 (fx-mali-slow541,
0.010 %), 128 (fx-tile-2809, 0.216 %), 20 (fx-lamps-opening, 0.082 %) and 41 (fx-deja, 0.004 %).
The Pixel 4 XL's bench also priced it slower than the full-size sheets on every frame but two of
stage 42 and one of stage 45: each span ends SCENE's pass, reduces SCENE's depth (through a copy
where the depth is not sampled in place) and composites over the whole of SCENE. In the phone's
play-through stage 40 drew 2.4 spans a picture and 29.9 passes with 6.9 breaks against 21 passes
with 3.3 breaks before the unit. The code stays for the tests. Where the tests ask it, it runs behind its start-up self-test (`RD_CHECK_SHEET_HALF`: a
16x16 picture of 4x4 blocks and an 8x8 target of 2x2 blocks of C and T cleared on the device, the
composite drawn and read back, every RGB within `RD_SHEET_HALF_TEST_BOUND` (2) levels of `S T + C`
from the bilinear taps and the alpha unchanged; lavapipe's largest is 2 after rounding),
under Vulkan alone, never on a start after a lost one. No config key:
`ICO_RD_SHEET_HALF=0|1|sabotage` is the tests' word (sabotage: the composite's source one reduced
texel right, which must fail). Off, the replay's hooks return at once: no slot reserved, no key
added, no depth kept. The lines: `sheet half: on (self-test passed: ...)` or `off for the run
(self-test failed ...)`, `the sheets target WxH (SCENE's ...)` at each new size, `a sheet drawn at
full size: REASON` once a reason, the 10 s line `window: sheet half: N sheets reduced in S spans (K
composites); R at full size: REASON n, ...`, and `--stats` `stats: sheet half on (...): N sheets
reduced, R refused, K composites; refused by reason: ...`. The rc bench prices the fog and the rest of
lists 4-6 apart: "the fog alone not drawn", "the fog's table sprite not drawn" (its offset sprite
drawn) and "lists 4-6 without the fog not drawn", each priced; "lists 4-6's sheets reduced" only
where the tests' word asks the unit and its self-test passed.

## The last step without SCENE's dead depth

After list 10 the game draws into SCENE only full-frame lerps of one colour (the dim, the
brightness step, a fade: Z ALWAYS, no Z write), the letterbox's two bars (black, LERP FIX, Z ALWAYS
with the Z write on) and, paused, the pause menu; list 12 reduces SCENE into DISPLAY. In play the
fades fold applies that run in the reduction ([RENDER_POST.md](RENDER_POST.md)) and list 11 draws
nothing. Where it cannot (two steps between levels on a row, the bars fading in, the pause menu),
the sprites are drawn with SCENE's depth attached: the bars' Z write is a key the flat entries'
form refuses (`sprite_ps` draws them), and their write makes the store plan load SCENE's depth
into that pass (20.9 MB on the Pixel 4 XL's effects and hall frames).

Those writes are read by nothing. The store plan's scan ([The store plan](#the-store-plan)) knows
every read of SCENE's depth in the replay (a Z test, DATE's stencil bit, PRIM.AA1's stencil pairs,
a depth view, the shadow commands, the fog and the crack fill's read after it, a command it does
not know) and past it (the present's effects depth, the temporal upscaler's capture at the upscale
point, a later replay that reads the depth before its clear, a readback, a pass window). A screen
draw's write under Z ALWAYS after the last of those is read neither by a later list nor by the
next picture (whose list 0 clears the depth first, or the plan keeps every store), and the DATE
snapshot, the softening and the fog's copy read SCENE's colour or the depth before the fog. So
`PlanDepth.lastKept` holds SCENE depth's last touch that is a read or a write other than a screen
draw's, and from it on (not before list 10: `port/render/rd_tail_depth.c` takes the last step
alone) the walk leaves such a write out and the plan counts it as no touch, so a pass begun after
that point loads and stores no depth. Two forms, chosen per replay by the scan:

- the writes off: a screen draw whose key keeps the depth attached, has Z ALWAYS, the Z write on,
  no DATE, stencil, PRIM.AA1 or alpha test's split has its Z write turned off (`rd_replay.c`
  `doScreen`, after the alpha planner). Its key is then the flat entries' form, so the bars are
  drawn by `sprite_straight_flat_fix_ps` instead of `sprite_ps`;
- the depth off: a screen draw on SCENE that reads no depth gets no depth target
  (`prepareDrawEx`: `DrawSetup.tdId` 0), so its pass begins without SCENE's depth or joins the open
  pass on SCENE that has none (the title's motion blur pass). Taken in a replay only where every
  screen draw on SCENE from the dead point is untextured or the scale is whole (the DATE cut's rule:
  at a fractional scale lavapipe sampled a textured draw a level apart with and without the depth
  attached) and no other draw kind lands on SCENE there; a draw while the open pass on SCENE has the
  depth joins it with the depth (the writes off alone). So at the Pixel 4 XL's fractional scale the
  rooms' softening composite (textured) keeps the depth attached and the title's untextured last
  step leaves it off.

Both keep every colour byte: the test is ALWAYS either way and the depth is not read in the dead
zone or after it. The start-up check `tail depth` (the last of the round) draws the last step's
forms (the dim at As 0 and at 76, the brightness at 7, a fade at 126, the bars at FIX 128 with the
write on, a band of corners apart under Cs As + Cd with the write on) through `sprite_ps` by the
screen planner's passes over a random destination three ways (the depth attached with the game's
writes, the depth attached with none, no depth) at 3040 x 1440 and at SCENE's own size, and
compares every byte, each form on its own: the second way decides the writes off, the third the
depth off, so a device that draws a form apart without the depth (lavapipe's linear path on the
corners' band) keeps the writes off with the depth attached. Without dual-source blending the
two-pass blend's alpha pass writes no Z and is left as it is. Sabotage draws the bars at FIX 0x7F
in the second and third ways (both forms refused). On in a release and a release candidate alike
behind the self-test (`RD_TAIL_DEPTH_DEFAULT`; the owner's ruling for lamps of 2026-12-12), its
verdict kept between starts once per key, a key for each SCENE size
([RENDER_PERF_4.md](RENDER_PERF_4.md#the-five-exact-units-on-in-a-release)), off for a start after
a lost one;
`ICO_RD_TAIL_DEPTH=0|1|writes|sabotage` ([TESTING.md](TESTING.md)). The rc bench's exact rows `the
last step's dead Z writes drawn and SCENE's depth attached (not left out)` and `the last step's
passes with SCENE's depth attached (its dead Z writes off)` draw the other way
([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#rows-that-keep-the-baselines-plans)).
Lines: `rd: tail depth: asked, held until its start-up self-test passes (the build's default, on in
a release): ...`; `rd: tail depth: on (self-test passed: 8758080 texels the same at 3040x1440 and
SCENE's 3042x1440, six last-step forms each, ...)`, where the third way differed `...; without the
depth refused: texel T, X Y, of case C, ...): the dead Z writes left out, the depth kept attached`;
`rd: tail depth: off for the run (self-test
failed at texel N, X Y, of case C, ...)`; once `rd: tail depth: SCENE's dead Z writes left out from
list 11, frame F (...; reported once)`; once `rd: tail depth: a screen draw on SCENE drawn without
its depth in list 11, frame F (...; reported once)`; a reason a replay kept the depth once each; the
10 s `window: tail depth: R of S replays with SCENE's depth dead in the last step, W dead Z writes
left out, D draws without the depth (P passes begun without it, J open passes joined without it;
K draws kept on an open pass with it, L by their state); kept: ...; the depth attached: N the
writes alone, N its self-test refused the depth off, ...`;
K draws kept on an open pass with it, L by their state); kept: ... (an unknown command, one met
earlier in the run, ...); the depth attached: ...`;
`--stats`: `stats: tail depth on|off (self-test ...): R of S replays with SCENE's depth dead in the
last step, C draws changed: W dead Z writes left out, D draws without the depth (P passes begun
without it, J open passes joined)`. Tests: `rd_tail_depth`, `rd_tail_depth_ab`,
`rd_tail_depth_sabotage` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

List 11 while the depth lives on. The dead point is never found while SCENE's depth is read after
the replay (the upscale point, an effects program; on the phone it was the crack fill at the end,
removed with the present fold, RENDER_PERF_2.md "The present fold (removed)"): the store plan keeps
it to the end and the unit says `the depth read after the replay`. Paused, the pause menu's list
then drew on SCENE with the depth loaded and stored for nothing: on the Pixel 4 XL at Enhanced
list 11's one pass loaded and stored 16.7 MB of colour and
20.9 MB of depth for 6 draws, 7.39 ms a picture by the per-pass stamps, and none of its draws
tests or writes the depth (Z ALWAYS, the Z write off, no DATE). So where the depth is read after
the replay (or a command the plan does not know kept it) and the unit is on, the scan also judges
list 11 alone, and the list is drawn in a pass of its own on SCENE that does not change the depth.
That pass begins at the list's first draw on SCENE: a pass open there (the aura's paste) is ended,
never joined. Two forms:

- Form A, without the depth: every draw of the list on SCENE is a screen draw that neither tests
  nor writes the depth (Z test off or ALWAYS, the Z write off, no DATE, no PRIM.AA1, no depth
  view). The same draws in the same order, with the same pipelines' colour state, into the same
  colour target; only the attachment set differs. The keys without the depth are made at the start
  with the others (each screen state is enumerated with and without the depth). There is no scale
  rule; instead a start-up check draws the pause menu's dim and nine image and sheet text bands
  (the menu lean's bands, by the general modules and by the lean entries) with the depth attached
  and without it, at SCENE's own size and scale and at 3040x1440 of 816x448, and compares every
  byte. Lavapipe drew a textured draw at a fractional scale a level apart with and without the
  depth (the DATE cut's finding: the two pipelines' fragment code rounds a tie apart), so a device
  where the check differs takes form B for a list with such draws.
- Form B, the depth read-only: where a draw tests the depth without writing it, or the check
  refused form A. The depth is bound with both aspects loaded, `readOnlyDepth`, and stored by no
  store op (the fog's read in place does the same); the pipelines are the same ones. A stencil the
  pass would not load (outside the shadow window it is DONT_CARE wherever the stencil is not kept
  with the depth: the desktop's and the PowerVR class's) is loaded instead, since a DONT_CARE load
  is a write; only a clear refuses the pass (each draw then opened a read-only pass of its own
  before this was so). A draw that
  would write the depth or stencil in that pass ends it.

The depth keeps the bytes the last pass with it stored, which is what list 11 would have left; the
plan keeps those stores because the depth is read after. A list with a draw that writes the depth
or stencil, or that is no screen prim, keeps today's pass. `ICO_RD_L11_NODEPTH=0|1|sabotage` (tests
only; sabotage takes a list whose draws write the depth by form A, and the check's second arm draws
another dim). Where the check's two arms are apart (not under the tests' sabotage) it first asks
for the next level of the OpenGL back end's second-source guard, where one is in force
(`rd__flat_hw_guard_raise`), and runs again; then it draws its cases with each arm drawn twice in
its list and reads the second: the same at every texel, the mismatch was the list's first pass's
on that driver and not the missing depth's, and the check passes (`rd: tail depth: list 11's own
pass without the depth: drawn once, apart at texel T of case C: ...; each arm drawn twice and the
second read: the same at every texel (the first pass's, not the depth's)`;
[RENDER_PERF_4.md](RENDER_PERF_4.md#the-lamps-exact-cuts-looked-for-and-the-opengl-es-gap)). The
rc bench's rows draw the other way. Lines: the check's `rd: tail depth: list 11's
own pass without the depth: its check passed: ... | refused at texel ...`, once `rd: tail depth:
list 11 in a pass of its own without SCENE's depth while the depth is read after it, frame F (...)`
or `... with SCENE's depth read-only, frame F (<why>; ...)`, once a reason `rd: tail depth: list 11
keeps SCENE's depth attached: <why> (frame F; ...)`, and the 10 s line's clause `; list 11 with the
depth read after it: L of M replays in a pass of its own (A without the depth, B with it read-only:
N a Z-tested draw, N a textured draw at a fractional scale), D draws, P passes begun without the
depth, Q read-only, E open passes ended for it, R read-only refused at the begin, K draws kept; the
depth attached: N a draw that writes it, N another draw on SCENE`. Example (a paused phone picture,
form A): `...; list 11 with the depth read after it: 301 of 301 replays in a pass of its own (301
without the depth, 0 with it read-only: 0 a Z-tested draw, 0 a textured draw at a fractional
scale), 1806 draws, 301 passes begun without the depth, 0 read-only, 301 open passes ended for it,
0 read-only refused at the begin, 0 draws kept; the depth attached: 0 a draw that writes it, 0
another draw on SCENE` (the numbers are an illustration, not a measurement).

The one picture after. The writes left out are read only by a later picture that reads SCENE's
depth before its own clear, and the store plan learns that in that later picture's own scan (a
read before its clear: the stores kept from then on), when the picture before, the unit's, has
already left them out. That one picture then reads a depth without the last step's Z writes under
the letterbox rows; it can differ on screen only where those rows are not drawn over opaquely again
(the bars fading in). A game whose pictures all read before their clear never has the point taken
(each picture's own scan refuses it as the depth read after the replay), so the case is a switch
from pictures that clear first to one that reads first: the store plan's own one-picture rule
for a carried depth, which it shares. A command the store plan does not know reads every depth and
never marks it as carried, so after the first one met in a replay of the game (not a start-up
check's) the unit keeps SCENE's depth for the run (`rd: tail depth: a replay kept SCENE's depth in
its last step: a command the store plan does not know met earlier in the run ...`). Holding the unit
until the plan has seen a picture would not help: a picture's scan only knows that picture's own
reads, and refuses the point for it already.

## The glow's reduction in two passes

On the opening's lamp and dark pictures on the Pixel 4 XL the glow draws WORK2's clear, the mask of
SCENE into WORK2 (`fx_mask_straight_ps`) or the lamps' meshes into it (`vu_np_ps`), the reduction of
WORK2 into WORK0 above 1x, the blur (`fx_glowblur_ps`, two small passes) and the paste of WORK3 onto
SCENE (`fx_paste_straight_ps`: 4 loads, one block). The rc bench put the whole glow at 10.6 to
11.2 ms there, the reduction alone at 4.35 to 4.5 and the paste at 3.1 to 4.0, the rest inside the
noise. The reduction is 408 x 128 WORK0 texels, each the area box of 7.5 x 11.25 WORK2 texels:
`fx_box9x13_ps`, 117 loads at fixed offsets and their weights for each of only 52,224 texels.

The aura's feedback read ([The aura's feedback read](#the-auras-feedback-read), `rd_aura_box.c`)
reads through the same area box and is already drawn in two passes: the box's rounded rows into a
ROWBOX (RGBA16 UINT, the destination's width x the source's height) by `fx_aura_rows16_ps` (16 loads
at immediate offsets) or `fx_aura_rows_ps`, then the destination's own draw summing them
(`fx_aura_sum_ps`). Its proof of the same bytes holds for any destination at its GS size at scale 1
read through that box, so `rd_glow_box.c` lets the path take the glow's WORK2 into WORK0 as well
(WORK0 checked as FEED128 is), with a ROWBOX of its own (408 x 1440 on the phone, 4.5 MB) so the
aura's and the glow's never remake each other's: 587,520 ROWBOX texels of 16 loads and 52,224 WORK0
texels of about 12 row reads, one pass more. On in a release and a release candidate
(`RD_GLOW_BOX_DEFAULT`), off for a start after a lost one; `ICO_RD_GLOW_BOX=0|1|sabotage`
([TESTING.md](TESTING.md)); no start-up check of its own (the aura's two passes have none: integer
arithmetic, proven; the rows' fixed window has `aura rows`). The rc bench's row "the glow's WORK2
texels of about 12 row reads, one pass more. On in a release candidate (`RD_GLOW_BOX_DEFAULT`), off
in a release and for a start after a lost one; `ICO_RD_GLOW_BOX=0|1|sabotage|checksabotage`
([TESTING.md](TESTING.md)). Asked for, it is held until its own start-up check passed
(`rd__glow_box_selftest`, `glow box` in the checks' order, run again at a new SCENE size): the
aura's two passes are on only on the tile-based classes, so on desktop Vulkan, D3D12, D3D11 and
OpenGL the integer ROWBOX and its integer read back had never been drawn in play. The check draws a
random RGBA8 source into an RGBA8 destination at scale 1 three times (the one-pass reduction by
`fx_sprite_ps`; the rows pass as `rd_aura_box.c` picks it into a ROWBOX, then `fx_aura_sum_ps`; the
one pass again, which must give its own bytes twice) and compares the two forms texel for texel, at
SCENE's own GS frame, texels, scale and Full pixel crop (left out at 1x) and at 2x. A difference:
off for the run (`rd: glow box: off for the run (self-test failed at texel ...)`); a case it could
not draw: held, "not run", never "failed" (`rd: glow box: held (self-test not run: ...)`), tried
again at the next SCENE size; passed: `rd: glow box: on (self-test passed: N texels of WORK0 the
same ...)`. The rc bench's row "the glow's WORK2
into WORK0 in one pass (not two: its rows into ROWBOX, then their sum)" draws the other way. Lines:
`rd: glow box: on (...)` at the first glow read, `rd: glow box: ROWBOX 408x1440 made (RGBA16 UINT,
4.5 MB)`, once `rd: glow box: the glow's WORK2 into WORK0 in two passes (ROWBOX WxH, then WORK0's
sum), frame F (reported once)`, a reason it kept one pass once each; the 10 s `window: glow box: N
of M glow reductions in two passes (ROWBOX WxH), K in one (...)`; `--stats`: `stats: glow box on|off:
N glow reductions in two passes, K in one (...)`. The rows' entry is counted on the aura rows' line
too (`window: aura rows: ...`). Tests: `rd_glow_box_ab`, `rd_glow_box_sabotage`,
`rd_glow_box_checksabotage` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## The glow's rows over the lamps' band

In a lamps picture (the light plan's LAMPS: the title's castle, the opening) WORK2 holds the fill's
(0, 0, 0, 0) and the lamps' meshes, and the lamps lie in a band of its rows (on the Pixel 4 XL's
title their tiles are the top 512 to 576 of 1440 rows). The reduction's rows pass
([The glow's reduction in two passes](#the-glows-reduction-in-two-passes)) still draws every one of
ROWBOX's 1440 rows, each texel 16 loads of its WORK2 row: on that phone the pass list's
`glow ROWBOX 408x1440 1 draws` is the second dearest of the glow's pieces after the paste's pass.

`port/render/rd_glow_band.c` begins the rows pass with ROWBOX cleared to 0 (an integer target: every
channel 0) in place of DONT_CARE and draws its one triangle under a scissor over the lamps' rows
alone. The rows come from `rd_lamps.c` (`rd__lamps_lit_rows`): the union of the lamps' and the sun's
fans' boxes the lamps' pass area already relies on ([The lamps' glow for
less](RENDER_LAMPS.md#the-lamps-glow-for-less)), clipped to WORK2, given in a LAMPS picture whose scan
knew every box, saw nothing else written into WORK2 and found the fill before the reduction, with
WORK2 at its full size and no pass window, and whose passes on WORK2 from the fill to the reduction
began with the fill's CLEAR to (0, 0, 0, 0), then loaded. Why the bytes are the same: a ROWBOX texel
`(c, y)` reads WORK2's row `y` alone (`fx_kernel_row` and the fixed taps load `int2(x, pos.y)`), and
is `R' = (16 R + Dx / 2) / Dx`; a row outside the band is all (0, 0, 0, 0), TEXA leaves a zero texel
zero for an RGBA32 source (the gate), so `R = 0` and `R' = 0`, what the clear leaves. The rows inside
the band, WORK0's sum and everything after it are drawn as before.

On in a release and a release candidate behind its start-up self-test (`RD_GLOW_BAND_DEFAULT`),
off for a start after a lost one; `ICO_RD_GLOW_BAND=0|1|sabotage` ([TESTING.md](TESTING.md)). The
self-test (`glow band`, the start-up checks' last): a random source whose rows outside a band are 0
read into a ROWBOX three times through the rows pass's key as play picks it (every row with
DONT_CARE, the band after the clear, every row again), read back and compared texel for texel, three
bands (the middle at the phone's step 240, the top at 295, the bottom at 131 with both clamps); the
sabotage leaves its band one row short, so it refuses. The rc bench's row "the glow's rows pass over
every row of WORK2 (not the lamps' rows alone, the rest of ROWBOX cleared)" draws the other way.
Lines: `rd: glow band: asked, held until its start-up self-test passes (the build's default, on in a
release): ...`, `rd: glow band: on (self-test passed: 38016 texels of ROWBOX the same with the band
cleared and drawn as drawn whole, three bands at steps 240, 295 and 131 by fx_aura_rows_ps)` or
`off for the run (self-test failed at texel ...)`, once `rd: glow band: the glow's rows pass drawn
over WORK2's rows A to B of 1440 alone (the lamps' boxes), ROWBOX cleared to 0 first, frame F
(reported once)`, a reason it drew every row once each; the 10 s `window: glow band: N of M glow
rows passes over the lamps' rows alone (R of T ROWBOX rows drawn, the rest cleared), K over every
row (...)`; `--stats`: `stats: glow band on|off (self-test ...): N glow rows passes over the lamps'
rows alone (R of T rows drawn), K over every row (...)`. Tests: `rd_glow_band`, `rd_glow_band_ab`,
`rd_glow_band_sabotage` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## The shadow tiles' masks

`port/render/rd_shadow_tile.c` keeps up to four RGBA8 textures of its own (not named targets), one
a shadow level the replay's composites read: `ceil(w / 2) x ceil(h / 2)` texels of a `w x h` level
(SHADOW0 424 x 256: 212 x 128, 108 KB; SHADOW1 106 x 64; SHADOW2 53 x 32), made again when the
level's size changes, drawn once a replay before the composites' pass begins (one pass each, its
colour not loaded: every texel is written) and read by the composites' DATE set-up in that pass
([RENDER_POST.md](RENDER_POST.md#the-shadow-tiles)). Nothing else reads or keeps them across
replays.

## A cleared source read as its colour

The aura (`staticBlur.c` `auraInspireBefore`, list 8) clears AURA_WORK, the frame's size at the
scene's scale, with a black sprite over the whole of it (which the replay records as the pass's
clear, `blurSpriteClears`), and the frame's aura objects are then drawn into it. `auraInspireAfter`'s
first sprite (`reduceCopyAlphaChannelOfWork1ToWork0`) reads the whole of AURA_WORK into WORK0 through
the box above 1x. With no aura object on screen nothing is drawn into AURA_WORK between the two, and
that sprite read a 2.5 Mpix clear at the phone's 2366 x 1080 to compute one colour: the phone's
pass timing (`[dev] perf_passes`, 3176 replays) has the AURA_WORK pass with 0 draws in every one of its
1540 aura replays and the WORK0 pass after it at 1.65 ms.

`rd__const_read` (`port/render/rd_const_read.c`, called by `doBlurSpriteDraw` for a sprite sampling
another target) draws such a sprite untextured, its RGBAQ the texture function of the clear's
colour, and the source is not read. The bytes are the same:

- every texel of a cleared target holds the clear's bytes C (the load op over the whole render area,
  or the pass `flushClear` records), so every tap any kernel loads is C, whatever the wrap and the
  clamp (`fx_load`: floor(C / 255 * 255 + 0.5) = C; the UINT view returns C);
- TEXA leaves an RGBA32 texel as it is (`gs_texa_expand`); a 24- or 16-bit source format is not
  taken;
- each kernel returns C for taps that are all C: nearest the one tap; the GS bilinear `gs_bilerp`
  C + (((C - C) f) >> 4); above 1x the weights of an axis sum to its divisor D (the box's overlaps
  of [lo, lo + S) tile it, S = D; the B-spline's four sum to 24576; a GS axis 16 - f + f or 1), so
  the row R = C Dx, R' = (16 C Dx + Dx / 2) / Dx = 16 C, and t = (16 C Dy + 8 Dy) / (16 Dy) = C;
- `fx_tfx(C, RGBAQ)` is computed on the CPU in the same integers (`constTfx`), and `fx_sprite_ps`'s
  untextured colour is RGBAQ itself; the alpha test, DATE, the blend and FBA read only that colour
  after the texture function. The forms an untextured sprite can then take (the clear of
  `blurSpriteClears`, the fx plan's constant fold) are exact for an untextured sprite of that colour.

What makes the colour known: `pendClear` (`port/render/rd_replay.c`), the one place a replay's clears
are queued, notes the clear of an RGBA8_UNORM target with the count of actions walked so far in the
replay (`rd__const_cmd`, called for every command from the list loop's `rd__replay_fold_at`: every
command but the state deltas, the NOPs and the deferred text). The note serves a sprite only when
that sprite's own command is the next action: any action between (a draw of any kind, a copy, an
exact blend, a shadow resolve, the second sprite of a folded blur pair) may write the target and
ends it, whichever target it names. SCENE is never taken (the MSAA epoch moves its clear to SCENE_MS
and resolves it back), nor a target whose colour texture changed since the note (`blurSwapTarget`),
nor a sprite sampling its own target; a sprite drawn into the noted target ends the note. With an
aura object drawn, the AURA_WORK read is kept as before.

The first sprite drawn so logs once, the summary line says `constant reads on` or `constant reads
off`, the 10 s pixel diet line counts `constant reads N (M target reads kept)` a replay, and
`rd_replay_tool --stats` prints `constant reads on: N sprites drawn in a cleared source's colour, M
target reads kept (the source drawn since its clear, or not cleared this replay)`
(`RdPerfRecord.constReads`, `constKept`):

    rd: constant reads: a sprite into WORK0 read AURA_WORK, which held only its clear (0,0,0,0): drawn with its colour (0,0,0,0), the source not read (reported once; [dev] constant_reads = false reads it)

`[dev] constant_reads = false` (`ICO_RD_CONSTANT_READS=0`) reads every source as before, the A/B
of ctest `rd_constant_reads_ab` (`port/render/test/rd_constant_reads_ab.cmake`: every named
target's PNG equal byte for byte, the same target reads counted either way, the phone's frames of
`port/render/test/fixtures/lists/constant_reads.txt` served at the phone's settings). AURA_WORK's clear itself is still
recorded here (its pass, 1.27 ms on the phone, is the store of the cleared 10 MB); the clear skip
(below, "Passes cut") leaves that pass out when the sprite the constant read drew is its target's
only reader in the replay.

## The full-frame reads at a large scale

On the phone at 2366 x 1080 (5.6 times the PS2's pixels) every pass that touches the whole frame
costs about 1 ms a 10 MB read or written. The effects' full-frame reads and what became of them:

| read | pass (the phone's timing, mean) | kept or not |
| --- | --- | --- |
| aura: AURA_WORK into WORK0 (`reduceCopyAlphaChannelOfWork1ToWork0`, box 2 x 4 GS texels a texel) | WORK0 424 x 128, 1.65 ms | served by the clear's colour when no aura object is drawn ([above](#a-cleared-source-read-as-its-colour)) |
| aura: SCENE into FEED128 (`copyCurrentFBToFeedBackArea`, the feedback, box 4 x 4 GS texels a texel) | FEED128 212 x 128, 4.9 ms (the pass after the paste; 1.6 ms was the mean of it and the alpha copy's pass before the paste) | kept: SCENE is the picture ([below](#the-auras-feedback-read)) |
| shadows: the count at its GS size | temporary 848 x 448, 2.4 ms | kept: it reads SCENE's stencil, not a colour ([the shadow count in one draw](#the-shadow-count-in-one-draw)) |
| glow: SCENE's alpha into WORK2 (`makeMaskPatternToWork2`) | WORK2 2366 x 1080, 2.9 ms | computed by the reduction where nothing else draws into WORK2 (below) |

**A reduced copy of SCENE would not give the same bytes.** The FEED128 read's kernel above 1x is
the area box of the step about the GS's own sample point (`common.hlsli` GS_RS_BOX, `fx_sprite_ps`):
the GS samples U = 64 k + 8 (12.4) for FEED128 pixel k, the centre of GS texel 4 k, so the box of
4 GS texels about it spans GS texels [4 k - 1.5, 4 k + 2.5), half a GS texel off their edges at
every scale, and it is summed in integers with the weights in 1/32 texel and two roundings (the row
to 1/16, then the texel). A GS-size copy averaged per GS texel (`box_reduce_ps`, float weights, one
rounding by the UNORM store) cannot weigh half a GS texel, and the GS's own bilinear at the GS size
would take one texel in sixteen (the PS2's point sample, which the box above 1x replaces on
purpose). At a whole scale the box's taps would line up with the copy's blocks only for a 1:1 read
of SCENE into a target at scale 1 of the GS size, which no frame has; and even there the copy's
float average rounds a half one way or the other by the driver, where the box rounds it up. So no
draw reads such a copy and none is made.

### The aura's feedback read

What the aura draws a picture while the game runs (`staticBlur.c` `auraInspireAfter` mode 2; the
PowerVR phone's pass timing at Resolution Auto, `[dev] perf_passes`, 1086 replays of this sequence,
median GPU time; its 10 s lines say the same, `aura FEED128 212x128 3.0 passes 3 draws 5.0-6.0 ms`,
`aura SCENE 1 draws 2.8 ms`):

| pass | what | median |
| --- | --- | --- |
| AURA_WORK (the frame's size), 0 draws | the clear | 0.11 ms |
| WORK0 424 x 128 | `reduceCopyAlphaChannelOfWork1ToWork0` (now served by the clear's colour: [constant reads](#a-cleared-source-read-as-its-colour)) | 2.65 ms read, under 0.05 ms served |
| FEED128, 1 draw | `copyAlphaChannelOfWork0ToFeedBackArea`, WORK0 into FEED128 | 0.09 ms |
| SCENE, 1 draw | `pasteFeedBackAreaToFB`, FEED128 over the frame: SCENE loaded and stored, 20.4 MB | 2.65 ms |
| FEED128, 1 draw | the bottom strip's clear (`systemStatus[0] == 0`) | 0.02 ms |
| FEED128, 1 draw | `copyCurrentFBToFeedBackArea`, SCENE read through the box: 10.2 MB, 27 136 texels of about 20 x 10 taps (5.4 M) | 4.9 ms |

At 1x (the box is not used: the feedback read takes the GS's own bilinear, four taps) the aura is
still these passes: the perf line's `aura 4.0` (`render passes 13.0 (lists 8.0, reduction 1.0, aura
4.0)`) is the three FEED128 passes and SCENE's paste, as in the issue 179 log of a Mali at 1x, and
`rd: aura box: ...` lines for ROWBOX appear only above 1x.

The last one is skipped while the game is paused (`systemStatus[5]`): the pause menu's pictures
have the aura at 3.0 ms. 4.9 ms is not its 10.2 MB: the reduction reads the same SCENE 1:1 with
four taps a texel (2.5 M texels, 10 M taps, and DISPLAY's 10.2 MB written) in 0.72 ms, and the
aura's own WORK0 box read (54 k texels of about 90 taps, 4.9 M) took 2.65 ms before it was
dropped. So on the PowerVR phone the box's per-tap loop over few texels is the cost (fx_sprite.hlsl
`fx_sprite_texel`: per tap the two axes' addressing, a load, its UNORM conversion, TEXA, four
multiply-adds; per row an integer division).

What an exact cut can and cannot be:

- **A reduced copy of SCENE made once** (the candidate the post sprites' half-texel finding already
  ruled out above for the other reads): not exact,
  for three reasons. The box is separable with a rounding between its axes (each SCENE row's sum of
  `wx t` rounded to `R' = (16 R + Dx / 2) / Dx` before the column sum), so any copy that sums rows
  together first, as a GS-size (one texel a GS texel) or any 2D-reduced copy does, has lost the
  rounding the shader takes per row; the box's edges are at `2 c16 - step32 / 2` in 1/32 texel,
  half a GS texel off the GS texel grid and alternating by a 32nd between FEED128 texels (c16 =
  round(U s) with U = 64 k + 8 and s = 591/128), so no fixed partition of SCENE lines up with every
  FEED128 texel's box; and an RGBA8 copy rounds its average where the box keeps 16 times the
  precision. A copy also saves nothing for this read: it reads SCENE once either way, and there is
  no second reader of SCENE at a reduced size in a frame (the glow's mask reads it 1:1, the fog
  in place).
- **The same box in two passes, exact** (shipped: `port/render/rd_aura_box.c`, `[dev] aura_box`,
  on by default on the tile-based GPUs). The box is split at its own seam, the rounding between
  the axes:
  - **pass A**, ROWBOX: an RGBA16_UINT texture of FEED128's width by SCENE's texture height (212 x
    1080, 1.8 MB, on the phone; the renderer's own texture, made again when the size changes,
    never in the pass dump), one triangle through `fx_aura_rows_ps`: at texel (c, y) the row's
    `R' = (16 R + Dx / 2) / Dx` (`fx_kernel_row`) of FEED128 column c's own x taps on SCENE row y.
    The column's taps come from its own GS X, U and su, computed as `fx_sprite_ps` computes them
    for that column (the same DrawCB; a FrameCB with FEED128's origin, scale 1 and no crop), so the
    box edges that move by a 32nd from column to column are each column's own: ROWBOX's x is the
    FEED128 column, never a fixed partition of SCENE (why the reduced copy cannot work). Every row
    0 .. H - 1 is written, the range of `fx_axis_y`, so every addressed row a box can touch is
    there. `R'` is at most 4080 (R <= 255 Dx), which the 16-bit words hold.
  - **pass B**, FEED128's own draw through `fx_aura_sum_ps` (the UINT build, t1 ROWBOX): the
    coverage and V of `fx_sprite_ps`, then for j = 0, 1, ... `sum += ROWBOX(c, fx_axis_y(ay.first +
    j)) wy(j)`, `t = (sum + 8 Dy) / (16 Dy)`, and the texture function, alpha test, blend and FBA
    of `fx_sprite_ps` (`fx_sprite_out`).

  Why the bytes are the same, against `fx_sprite_texel`'s FXF_ABOVE1X branch: (1) both passes bind
  the one-pass draw's DrawCB; (2) at FEED128's scale 1 the X of column c is `ox + 16 c` in both,
  every float step of it exact (so no contraction or rounding mode can move it); (3) U is the exact
  truncated quotient whatever its float steps round to (`gs_div_trunc_rcp`), su one correctly
  rounded multiply and a round, so the axis's first tap, count, weights and Dx are the same
  integers; (4) a row's `R'` is the inner loop's taps (`fx_texel(int2(ax.first + i, ay.first + j))`
  is `fx_texel_at(fx_axis_x(ax.first + i), fx_axis_y(ay.first + j))`, pass A's y that
  `fx_axis_y`), weights, order and rounding; (5) pass B adds the same `R'` with the same `wy` in the
  same order j, and the sum stays under 2^32 (`sum(wy R') <= 24576 x 4080`), so the integer
  additions are exact in any order; (6) everything after the sum is the same function of the same
  t. `fx_sprite_ps` itself is unchanged (its SPIR-V the same instructions, only the ids renumbered).
  Where it applies: only that sprite (FEED128 drawn from SCENE), above 1x (at 1x the sprite takes
  the GS's own bilinear, four taps, no box and no loop to shorten), with the box (not under
  `[dev] aura_kernel = gs`), without a destination read, a self-sample or a depth target, the
  colour mask whole and FEED128 at its GS size; anything else draws the one pass, named once
  (`rd: aura box: the feedback read drawn in one pass: <reason> (reported once)`) and counted in
  the 10 s line. Its two keys (`fx_aura_rows_ps` into RGBA16_UINT, `fx_aura_sum_ps` as the
  sprite's own key) join the start-up set while it is on. The switch: `[dev] aura_box = auto`
  (the profile's, `RdProfile.auraBox`: on on the tile-based classes, Adreno, Mali, PowerVR, Apple
  and another tiler, which share the cost model here: few texels with a long loop each; off on
  desktop Vulkan, D3D12, D3D11 and OpenGL, not measured there), `on`, `off`
  (`ICO_RD_AURA_BOX=1|0`). The lines: `rd: aura box: the feedback read of the picture above 1x in
  two passes (...) (<why>)` or `... in one pass (<why>)` at the start, `; aura box: two passes` or
  `; aura box: one pass` at the end of the profile line, `rd: aura box: ROWBOX WxH made (RGBA16
  UINT, N MB)`, `rd: aura box: N feedback reads in two passes (ROWBOX WxH), M in one pass (...)`
  in the 10 s block, and the pass list's `aura ROWBOX 212x1080 1 draws` before the FEED128 pass
  (`[dev] perf_passes`, the replay tool's `--pass-times`). The cost: the same taps (4.6 M in pass
  A, 0.27 M reads in pass B against 5.4 M), one render pass more, ROWBOX stored and loaded once
  (1.8 MB each way, about 0.4 ms at the phone's ~1 ms per 10 MB); the saving is the share of the
  4.9 ms that is the long loop's serial length (229 k loops of about 20 taps and 27 k of about 10
  for 27 k of about 200), unmeasured until the phone's rc. Tests: `rd_aura_box_ab` (every target
  byte for byte on the dump corpus and the phone frames, one pass and one draw more a read) and
  `rd_blur` case `aura_box` (FEED128 byte for byte at 2x, 2364 x 1080 and 1.5x)
  ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).
- **The measurement**: `[dev] aura_kernel = gs` (`ICO_RD_AURA_KERNEL=gs`,
  `port/render/rd_aura_kernel.c`) draws that one sprite with the GS's own bilinear at its sample
  point (no box: the PS2's taps, the picture not the default's, the feedback shimmering above 1x;
  logged once as `rd: aura: the feedback read of SCENE into FEED128 drawn with the GS's own taps
  ...`). One session on the phone with `[dev] perf_passes = true` with and without it, in the same
  room, gives the FEED128 pass's time without the box: near the reduction's per-texel rate means
  the loop is the cost (what the two-pass box above cuts); near 4.9 ms means the pass's cost is
  elsewhere (the tiler's handling of SCENE between the paste and the read). With
  `aura_box = off` it measures the one-pass box alone.
- **The paste** (2.65 ms) is SCENE's load and store around one full-frame draw: on a tiler a pass
  of its own because the read after it samples SCENE. Drawing the paste in the pass before it
  (list 7's last SCENE pass, or the fog's) would save the pair (~2 ms) only where nothing between
  reads SCENE, and the aura's own passes between are on other targets; it is a pass-merge question
  of the store plan's kind, not this package's (not done).
- **AURA_WORK's clear** (0.11 ms) has no reader in mode 2 without an aura object (the constant read
  serves WORK0): skipping it would save its store, a tenth of a millisecond: not done.

The measurement script `docs/port/evidence/perf/phonegpu.sh` (orchestrator, lavapipe
under the phone's profile) prints these passes per dump with the reduction's beside them.

## The menus on the phone

The PowerVR phone's 10 s lines with `list 11 SCENE 5 draws 9.55 ms` and `list 11 SCENE 9 draws
7.44 ms` (the block after it, which ends in the game) cover the pause menu and the
port's Settings pages: the `menu screen` lines of those blocks are 57 -> 80 -> 92 -> 80 -> 88 and
88 -> 80 -> 57 -> 54 (57 the pause menu, 80 to 92 the Settings layouts opened from it, 54 the game).
In the game list 11 is 1.15 ms (the fades: brightness, fade, letterbox). The pass timing says the
same per pass: list 11 with the fades' 2 to 4 draws 1.0 to 3.0 ms, with the menus' 7 or 8 draws 9.3 to
10.0 ms. With the menus up list 11 holds the fade sprites, the layout's own sprites and the menus'
words as sheet text (`ui_draw_menu_text`): the fades fold does not take that list (the pause menu's
layout is drawn after the fade, [RENDER_POST.md](RENDER_POST.md#the-fades-fold)), and the 1x bake did not
cover it, because the phone's scene is 2.109 times the PS2's height and its strips are at scale 2
(`mfScale`: `ceil(2.109 - 0.25)`), which `font_sheet_ps` rebuilt per pixel (a gather, nine loads,
about sixteen integer divisions). 2x pages are now baked too (on the tile-based classes only, issue 126), byte for byte
([SHADERS.md](SHADERS.md#sheet_texthlsli), **The 2x bake**); the phone's menu pictures should lose
most of the difference to the game's 1.15 ms, unmeasured until the phone shows it (the same 10 s
lines with the pause menu up; `[dev] sheet_shader = true` draws them as before, the A/B).

**The glow's WORK2 is the game's mask, not a copy.** `makeFullScreenFlareBefore` fills WORK2
(`fillWork2`, recorded as WORK2's clear), draws the sun's fans into it when the sun is up
(`dispSun`), then `makeMaskPatternToWork2` draws SCENE into it 1:1 with MODULATE by RGBAQ 0 (the fx
plan's alpha-only form, `FXF_ALPHA_ONLY`) and the alpha test LESS 0x81 with AFAIL KEEP: a texel holds
SCENE's alpha (bilinear at the texel's own GS position) where that alpha is under 0x81, else the
fill. `reduceWork2ToWork0` reads all of it into WORK0 through the box (2 x 3.5 GS texels a
texel). It is not a snapshot for the paste (the paste reads WORK3) and not the blur fold's. Where
nothing else draws into WORK2 after the mask (no lamps) and nothing else reads it, the reduction
computes each WORK2 texel it weighs from SCENE instead, byte for byte (the mask's coverage, its
four alpha loads, the alpha test, the fill; `fx_frame_ps` with `FXF_GLOW_MASK`): neither the fill
nor the mask is drawn, and WORK2 holds no mask; where the sun's fans drew into WORK2 the fill and
the fans are drawn, the mask alone is not, and the reduction loads WORK2 where the mask keeps a
texel (`FXF_GLOW_KEPT`) ([The glow's mask in its
reduction](RENDER_POST.md#the-glows-mask-in-its-reduction); `[dev] glow_fold`). That is the
default on the immediate-mode GPUs only: on the PowerVR phone the saving expected (the WORK2
pass, 2.9 ms in a glow replay) was lost several times over to the reduction's extra work (the mask
and its four SCENE alpha loads at every one of about 70 taps a WORK0 texel): `glow WORK0` went
from 2.3-3.3 ms to 10.4-11.4 ms a glow replay, so every tile-based GPU draws the mask's pass by
default (the profile's `glowFold`, [RENDER.md](RENDER.md#the-device-profile)). The pass
dump's WORK2.png is the mask only where the fold is off (the replay tool's `--pass-dump` keeps it off
unless `ICO_RD_GLOW_FOLD=1`).

## The upload ring shrinks

Not a work buffer; kept here because RENDER.md is at its size cap (issue 126, finding F3). Each
frame slot has an upload ring (`g_rd.ring`, `ringCap`; `port/render/rd_ring.c` `rd__ensure_ring`)
that starts at 4 MB and doubles to the frame's need. A stage change that replaces many textures
needs tens of MB for one frame (the playthrough's lines "the upload ring of frame slot 0 grows to
128 MB (this frame needs 68 MB)"). A ring that only grows would keep two 128 MB rings
in video memory on a 1 GB card beside 19 work targets and the stage's textures, and the replays
after the stage change waited 100 to 160 ms on the frame fence with 8 to 12 ms of timed GPU work
and nothing created.

The rule, per slot (`rd__ensure_ring`, called once a replay with the replay's need):

- a replay whose need is under a quarter of the slot's capacity, the slot's last picture having
  written under a quarter too, counts one in `g_rd.ringSmall[slot]`;
  a replay that needs a quarter or more, or a growth, sets the count to 0;
- at `RD_RING_SHRINK_REPLAYS` (300) in a row the slot's ring is remade once, at twice the most those
  replays needed (rounded up to a doubling of the floor), `RD_RING_SHRINK_FLOOR` (16 MB) at least.
  The old ring's destruction is deferred, so the frames still in flight keep reading it. The log says
  `the upload ring of frame slot N shrinks from K to M MB in T ms (300 replays needed at most ...)`;
- not again until the slot's ring has grown: a load costs calm play at most one new buffer a slot;
- a new buffer in calm play is itself a stop where each graphics call is slow. Where the last ring
  took longer than `RD_RING_SHRINK_MS` (4 ms, a quarter of a picture at 60 a second) to make, the
  ring is kept, with one line that says so, unless the bytes freed are one part in
  `RD_RING_SHRINK_PART` (64) of the memory budget the device reports or more. A device that reports
  none (OpenGL) and is slow keeps the ring;
- a shrink that cannot be made (`newRing` refused) keeps the old ring until the next growth.

300 replays in a row is 5 seconds at 60 replays a second. `checkRingShrink` in
`port/render/test/rd_present_test.c` runs the rule on a real ring: the count, the one step at the
300th, no second ring in calm play, the reset by a quarter-size frame and by a growth, the floor, and
the ring kept where making one is slow.
Whether the card was short of memory is in the log: [RHI.md](RHI.md) (`videoMemBudget`).

### What the ring is sized by

`port/render/rd_ring.h`. Making a larger ring is a stop where each graphics call is slow: on a
Chromebook (OpenGL ES through a virtual machine's driver) 100 to 500 ms each, by its logs. The
estimate (`rd__estimate_ring`) counts what the picture will write, as it is most likely drawn: a
mesh's upload once, and only where the device does not hold it; a command's blocks for one draw in two
passes, or for each batch's cut and kick where a code 36 command goes without the native draw; the
index list of the command's own batches; a quarter more for what that leaves out. Counting
the worst case instead (every VU command as a code 36 command drawn a batch at a time in four passes,
`4 (2 batches + 1)` blocks, with its mesh's upload whether or not the device holds it) asks for 7 to
18 times what a settled picture writes. The ring asked for has room besides for what the safeguard
below keeps free (the most one command can write, or the pre-pass's entries at their most), so an
estimate that holds makes no ring in the middle of a picture. Settled replays of the fixtures, Vulkan, KB:

| fixture | the worst case | the estimate | written |
| --- | --- | --- | --- |
| fx-gate | 4618 | 745 | 353 |
| fx-gate2 | 7029 | 814 | 380 |
| fx-loss95 | 6428 | 1382 | 890 |
| fx-phone-2381 | 9989 | 2140 | 1247 |
| fx-maingate | 10576 | 2228 | 1293 |
| fx-mali-slow541 | 14201 | 2796 | 1537 |
| fx-vu-plain-0300 | 25674 | 2948 | 1971 |

The likely form can be too little, so a ring that is too small in the middle of a picture is no lost
draw: before the pre-pass and before each command of the walk `rd__ring_short` asks whether what is
left holds the most the command can write; where it does not, the held VU run is drawn and a larger
ring takes over, empty. The commands recorded so far read the old ring, which is kept until its frame
slot comes round; what remembers a place in the ring forgets it (`rd__replay_ring_moved`: equal
uniform blocks, the zero bones, t5's base, the skin check's blocks) and a pre-pass entry's bones and
stream are written again from the command's payload when its draw comes (`vuPreAgain`). No byte is
read back from a ring: its mapping is for writing, a read of it is undefined on OpenGL with buffer
storage and on Direct3D 12, and slow in write-combined memory (`tools/check_ring_reads.py` holds the
renderer's sources to it). A device that refuses the larger ring keeps the
old one, and what does not fit in it is not drawn in that picture. No growth waits for the GPU. On
OpenGL ES without buffer storage a buffer is made without contents, no byte of it sent
(`port/rhi/gl/gl_es_fall.c` `gl_es_fall_buffer_make`).
Each growth is one log line, and the window's 10 s block has one:
[PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md). `rd_upload_ring*` in `rd_upload.cmake` are the
tests.

## Without the sprite planes

Not a work buffer; kept here because RENDER.md is at its size cap (issue 161). A screen-prim triangle
command (a GIF triangle list: the title's and the boot's shapes, the lightning's STQ strips) draws
through the sprite planes builds (`sprite_plane_*_vs`, `sprite_stq_plane_*_vs` with
`sprite_ps_planes`, `sprite_texa_ps_planes`, `sprite_stq_ps_planes` and their twins;
`port/render/rd_screen_planes.c`, RENDER.md "Screen planes"): each triangle's colour and STQ
planes per GS pixel, the same values at every frame width. A device can run without them.

**The fallback.** `rd_set_sprite_planes_off(why)` (the window, from `[dev] pipeline_skip`) or
`ICO_RD_NO_SPRITE_PLANES=1` sets `g_rd.spritePlanesOff` (`rd__sprite_planes_init`, in `rd_init`, or
at once when the device is already made). Then `rd__plane_pass` converts nothing,
`rd__screen_planes_want` keeps the plain sprite build for every pass, its STQ ones too, the start-up
set holds the plain keys in place of the planes ones (`rd__enumerate_reachable_screen`: the plain
STQ keys join it), and a planes key that still reaches `rd__get_pipeline` is never created (one
line, its draw skipped). The picture: the GPU's screen-space interpolation of the corners instead
of the planes, the path a fractional scale already takes (`rd__planes_dropped`). It was
byte-identical on every dump measured (`rd_noplanes_ab`, 2026-10-30, lavapipe: the title's
rd-00200 and rd-00350 and the boot's rd-00600, 2 commands each through the plain builds, 0 of 18
targets differ; a capture without planes keys, 0 commands, 0 differ). A colour a level apart on
some pixels (the 4:3 columns of a wide frame not the 4:3 frame's) is possible in principle,
at a fractional scale, and was not seen. The lines:

    rd: pipelines: the sprite planes builds are not made on this device (the driver hung creating them on 2026-10-30, compiler E031.41.03.47; [dev] pipeline_skip); their draws take the plain builds (...)
    window: sprite no-planes: N commands in these 10 s (the sprite planes builds off)

(the second, in the 10 s block after the pixel diet line, counts the commands of those 10 s that took
the fallback, `port/platform/window_pipeline_skip.c`;
`RdPerfRecord.spriteNoPlanes`, rd_replay_tool `--stats` "sprite no-planes N").

**The record.** `[dev] pipeline_skip = "sprite_planes; <device>; <driver>; <date>"`
(`port/platform/pipeline_skip.h`): written by the window (`port/platform/window_pipeline_skip.c`,
after `rd_init`)
at the start that follows an end while preparing the graphics whose activity note names only that
family (a lazy run's single creation, or a batch whose named vertex shaders are all planes builds,
none unnamed); used on every start whose device name (`rhi_adapter_name`) and driver (the
compiler build of `RhiLimits.compilerVersion`, else the version of the driver text) match it, case
ignored, an empty field matching any; kept and not used on another device or driver (a driver
update tries the family again). `""` or a deleted line makes the family again. The lines:

    window: pipelines: the previous start ended while the graphics driver created the sprite planes builds (<note>); [dev] pipeline_skip = "<value>" written to <config>: this start and every start after it on this device and driver draw without them (pipeline_skip = "" makes them again)
    window: pipelines: the previous start's end names no one family the game can draw another way (<note>); [dev] pipeline_skip is not written
    window: [dev] pipeline_skip names <device> with driver <d>; this device is <device> with driver <d>: the sprite planes builds are made (the record is kept)

and the box on the start that writes it ("The last start closed because the graphics driver stopped
while preparing some of the shapes on the screen. ...").

**The careful order.** Under the careful policy (one thread, the cache written after each batch)
`rd_precreate_pipelines` moves the sprite planes builds after every other key (`planesLast`) and
`createKeys` makes each one a batch of its own, so the cache holds the rest of the set before the
first of them and the batch's note (`creating pipelines N of M: ...`) names one pipeline: an end
inside it is that family's for the next start. The line: `rd: pipelines: the careful set makes its
N sprite planes builds last, one a batch (...)`.

**The in-flight key.** A batch's note names its first and last key and its vertex shaders; a
stall inside a batch that mixes families named none of them on its own (issue 161's 212-219). The
note now also names the key inside the driver: `creating pipeline 217 of 587 (in batch 212-219):
<key> (<vs> N words + <fs> M words)` (`rd_pipeline.c` `noteKey`), the same form as a lazy run's
creation, so the next start's "the previous run ended while: ..." quotes it and the record above can
take its family. On the careful set's path (Android: one `rhi_create_pipelines` call a key) it is
written before the driver's call; elsewhere the Vulkan backend calls the batch's `begin` and `end`
hooks around each `vkCreateGraphicsPipelines` (`rhi.h` `RhiPipelineBatch`, `vk_pipeline.c`
`vkr_pipe_compile_hooked`), the renderer keeps which keys are inside the driver, and the calling
thread's wait (every 50 ms) names the key when exactly one is (several at once on threads keep the
batch's note until one is left). On Android the note goes to the disc before the call returns
(`diag_host.c` `act_sync_note`); the other backends do not call the hooks.

**The free-memory floor (Android).** Before each pipeline of the careful set, and after each batch
of the usual one, the set asks `ico_diag_low_memory_stop`, which now also reads MemAvailable
(`ico_diag_device_memory`, the "device N MB available of T MB" words): under the floor the set stops
as at the system's low-memory signal. The floor depends on the driver class
(`port/platform/memory_floor.c` `ico_memory_floor_driver`, from `rhi_limits()`'s vendor id and
driver text, set by the window before the set: `window_pipe_finish.c` `window_pipe_floor_driver`):

| driver | floor | a stop at it |
| --- | --- | --- |
| Qualcomm's own (vendor 0x5143, the driver text naming neither Mesa nor Turnip, the Vulkan driver id not Turnip's 18), and a driver not known yet | 17 % of MemTotal, at most 2048 MB on a device of more than 8 GB (696 MB on 4 GB, 1392 MB on 8 GB, 1915 MB on the Retroid Pocket 6's 11265 MB, 2048 MB on 12 and 16 GB) | as the low-memory signal's: the rest made on first use, `set: stopped at the system's low-memory signal (<words>)` in the activity file, the next start lazy |
| any other (Turnip, PowerVR, Mali, Adreno under Mesa, ...) | the set's need with a margin: 17 % of MemTotal, at most 512 MB on a device of more than 8 GB | for this start only: the rest made in the background ([PIPELINES.md](PIPELINES.md#the-background-finisher)), the next start makes the set again |

Up to 8 GB the two rules give the same 17 % (with the game running a 4 GB phone has 0.8 to 1.5 GB
available, so an absolute floor would stop every set there). `[dev] pipeline_memory_floor_mb` sets it
in MB for every class, 0 turns it off (exported as `ICO_PIPELINE_MEMORY_FLOOR_MB`). The floor in
force is logged at the set's first ask with the class, and the stop names it the same way:

    ico_pc: pipelines: the free-memory floor is 512 MB (the set's need with a margin: 17 % of total, at most 512 MB above 8 GB; Qualcomm's own driver keeps 17 % of total, at most 2048 MB above 8 GB); another driver than Qualcomm's own; N MB available of T MB now
    ico_pc: pipelines: the free-memory floor is F MB (Qualcomm's own driver: 17 % of total, at most 2048 MB above 8 GB; other drivers at most 512 MB); Qualcomm's own driver; N MB available of T MB now
    ico_pc: pipelines: the start-up set stopped at N MB available of T MB (floor F MB, <rule>; <class>): the rest made in the background and on first use
    ico_pc: the start-up set stopped at the free-memory floor (N MB available of T MB, floor F MB) on another driver than Qualcomm's own; the next start makes the set again
    ico_pc: the start-up set stopped at the free-memory floor (N MB available of T MB, floor F MB); the next start makes the pipelines as the game needs them, with no start-up set

(the last on Qualcomm's own driver, followed on a floor stop by `ico_pc: the next start makes the set again instead when the pipeline cache file for this shader set is on disk and not empty ...`; `[dev] pipeline_memory_floor_mb` in place of the rule's words
when the setting gives the floor; `window: pipelines: the start-up set stopped at the free-memory
floor on Qualcomm's own driver: the rest is made on first use, not in the background` after it).

**The retry on Qualcomm's own driver (issue 123).** A stop at the floor there made every later
start skip the set (the pipelines made on first use), which never healed: on the Xiaomi Pad 6S Pro
the set stopped at 485 of 671 with 1940 MB available of 11453 MB (floor 1947 MB) while that
driver's compiler held about 3.1 GB, and the 1.4 MB cache file the stop had written held those
485. The compiler is what ran the device low, and a pipeline the cache holds is created from it
without the compiler. `ico_memory_floor_retry` (kept with its test, `memory_floor_test`) holds the
rule that made the set again after a floor stop only on Qualcomm's own driver with this shader
set's cache file on disk, not empty and loaded by the renderer (`rhi_pipeline_cache_loaded`), and
at most once in a row (the stop line's ` after a retry` mark, `ICO_MEMORY_FLOOR_RETRIED_MARK`,
`ico_memory_floor_line_retried`, `ico_diag_startup_prev_floor_retried`). Issue 123's file had been
written under another driver and was refused, so that rule made no set, and every later start of
the version none either. The window resumes the set instead ([PIPELINES.md](PIPELINES.md#stop-and-resume)):
a start after any stop the next start follows (the floor on Qualcomm's own driver or the system's
signal) makes the set again from the place the stop recorded, in half the batches, whether or not
the cache file loaded (`window_pipe_floor_retry` in `port/platform/window_pipe_finish.c`, after
the device is made: `window: start-up set: resumed at pipeline N of M ...`); a start that ends
inside the resumed set steps as an end in a set does (`diag_host.c`
`ico_diag_startup_pipeline_set`).

**Why two rules.** The 17 % rule was tuned for issue 161: the Retroid Pocket 6 (11265 MB, Adreno
740 on Qualcomm's own driver) stalled inside that driver's pipeline compiler at 1693 MB available
with no system signal and was ended 18-20 s later, so on that driver the floor guards against the
compiler itself, and the 1915 MB floor still stops that reading (`memory_floor_test`). Elsewhere
Android's MemAvailable is cautious on a phone with much memory: the PowerVR DXT-48-1536 phone of
15552 MB showed 2554 MB available at one start's set (under the plain 17 %, 2643 MB: the set
stopped after 33 of 1193 and the title waited 13.6 s), 2283 MB at another's (which ran to its end)
and 1823 MB at a third's, under the 2048 MB cap: that set stopped after 33 of 1196 too and in play three
VU pipelines made on first use took 0.63-0.81 s each on the render thread, one 2.2 s freeze with
the sound held back. What the set itself needs, from the log of the start that ran it to its end on that phone: the process held 183
MB at the set's start and 251 MB at its end (about 70 MB resident for 1193 pipelines; the cache file
is 39 MB), 415 MB at most in play with the set made, and 694 MB at most while the VU batches
compiled on 7 threads (the compilers' working memory, about 70 MB a thread, given back after each
batch). A 512 MB floor covers the set's resident growth about 7 times and the background
finisher's 4 threads (about 280 MB) close to 2 times; the system's low-memory signal (asked after
each batch, and before each of the finisher's) stays the real guard on every driver.

**The creation limit (Android).** The watchdog's limits are not in force before the game starts,
and the GPU hang limit counts waits for the GPU, not a driver call. On Android a note that names a
pipeline being created (the set's batch, a lazy run's single one) with neither the note nor the
set's count moving for 10 s before the first Main tick (the start-up set, `PIPE_STALL_START_S`) or
30 s in play (a lazy run's first-use creation, `PIPE_STALL_PLAY_S`: a Vulkan 1.0-era compiler may
take over 10 s on a VU merge shader) (`port/platform/diag_host.c` `pipe_stall_step` over
`port/platform/gpu_hang.c` `ico_pipe_note_creating` and `ico_pipe_stall_step`; off with the GPU hang
limit, `[dev] watchdog = 0`) ends the run in order. The background finisher's note (`creating
pipelines A-B of M in the background: ...`) stays up from its batch's start until the next presented
picture takes the batch, which a movie or a long load does not make, so it counts as a creation only
while some of the batch's compiles have not returned, and each compile that returns is progress too
(the Vulkan backend's count of them, `rhi.h` `RhiGpuProgress.bgPipesDone`/`bgPipesLeft`, read by the
watchdog through the window's GPU progress; the render thread's hang watch reads the note the same
way). So a movie of any length over a finished batch is not a stall, and a background compile that
does not return for the limit's time is (`gpu_hang_test` `testStall`). The line:
`ico_pc: the graphics driver has not returned from creating a pipeline for N s (pipelines D of T; the
background set's compiles: R returned, U not; the limit L s before the game starts|in play): the run
ends now, ...`, the report, the box, an exit; the activity file keeps the note for the
next start. The end also writes the stall mark `<activity file without .txt>-stall.txt` (the version,
then the note): every start of that version, on any Android, takes the VU programs' plain entries
(`ico_diag_startup_stall_end`, the window's `rd_set_vu_plain_only`; the `ico_pc: a run of ... ended
when the graphics driver did not return from creating a pipeline (<note>)` line says every start of
the version takes the plain VU vertex shaders, and the `window: a run of ... ended ...` line says the
start draws with the plain 3D vertex shaders), so a slow compiler cannot end the same pipeline every
run; a start of another version deletes the mark (`ico_pc: version V ended a run ...`: the running
version tries the extended VU vertex shaders again). Below Android 9 any counted end in the
pipelines also takes them, for the next start only. `diag_test`'s activity case holds the mark.

**What issue 161's logs show.** The Retroid Pocket 6 (Adreno 740, compiler E031.41.03.47; the
careful set) stopped inside batch 212-219 of 587 with 216 made: that batch mixed the planes
builds (`sprite_stq_plane_world_vs`, `sprite_plane_world_vs`) and a plain one (`sprite_world_vs`),
so which pipeline did not return is not known. The same `sprite_stq_ps_planes` family compiled in
0.08 to 0.10 s in batch 148-155 of that start. The device's available memory fell from 3340 MB (2 s,
147 made) to 1693 MB (23 s, 211 made) while the process stayed at 205 to 214 MB; an earlier start
on the same console drew Android's "running critical" signal at 1900 MB available at pipeline 211,
and its freeze record names a plain build (`program 11 ... sprite_world_vs + sprite_ps`). No
watchdog line ends that log: the system ended the app 18 to 20 s into the stall. The record
above protects the starts after an end that names the family alone; the careful order makes such a
note certain; the creation limit makes the end the game's own.

**Tests.** `rd_vu_frac_test` (`testSkip`, CPU): the set with the planes off holds no planes key and
the plain twin of each, no conversion, the counter, and the clear gives the set back key for key.
`pipeline_skip_test` (`port/platform/test`): the family of the issue's notes (the mixed batch
and the earlier plain build name none; a single planes build and a lazy creation name it), the value
read back, the device and driver match, the clear. `rd_noplanes_ab` (`port/render/test/
rd_noplanes_ab.cmake`, `port/render/test/fixtures/lists/noplanes.txt`): the title's and the boot's fixtures (one planes key
each, program 9 vs 22 fs 28) with and without the planes: 2 commands each through the fallback
(`expect=fallback:2`) and every target byte for byte; a capture without planes keys byte for byte
with none.
