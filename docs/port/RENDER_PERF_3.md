# The renderer's performance records, continued further

The renderer's performance records continued from [RENDER_PERF_2.md](RENDER_PERF_2.md) (the repo
keeps every file under 256 KiB): stage 40's lists 7-9 accounted, and the aura's paste in floats.

## Stage 40's lists 7-9, accounted

**What was measured on the phone.** The Pixel 4 XL's floor rows on stage 40's deja vu picture (an
aura object drawn; Enhanced, 3040x1440, motion blur and softening off): the picture 39.2 ms; lists
0-2 with the reduction and the present 13.6; the shadows 7.4; lists 4-6 and the fog 7.8; the crack
fill 1.8; what the step "lists 3-9 and the crack fill: + the aura" adds is about 8.6 ms, with 7
passes more, 21.4 MB more loaded and 36.2 MB more stored. The same run's traffic line names the
passes (MB loaded/stored, colour then depth): aura AURA_WORK 0.0/16.7 and 20.9/0.0, WORK0
0.2/0.2, FEED128 0.1/0.1, SCENE 0.0/16.7, FEED128 0.1/0.1, ROWBOX 0.0/2.2, FEED128 0.1/0.1;
the crack fill's own pass on SCENE before them 0.0/16.7.

**How it was counted.** `rd_replay_tool` replays the dump at the phone's setting (the tile
columns forced by their `ICO_RD_*` words, `ICO_VK_FAKE_VENDOR=0x5143`, `ICO_VK_FAKE_ADRENO=1`,
and `ICO_VK_FAKE_NO_DST=1`: the phone has no local read, so the paste reads SCENE through the
swap, as on the phone; without that word lavapipe takes another path for the aura's passes),
`--enhanced --present 3040x1440 --full-height --full-pixel --game-selftests`, under a Vulkan layer
that counts per draw the fragment shader invocations and the occlusion samples and prints each
pass's attachments with their load and store ops. The pass list matches the phone's traffic line
pass for pass (19 passes).

**The account** (lists 7 and 9 draw nothing on this picture: no glow, no list 9 command; every
pass below is list 8's; "shaded" is fragment shader invocations on lavapipe):

| pass | target, area | load / store (phone MB) | draws: entry, shaded | reads a fragment | integer texel arithmetic |
|---|---|---|---|---|---|
| crack fill (held to list 8) | SCENE (the swap) 3042x1440 | none / colour 16.7 | crack_straight_22_ps 4 353 624; crack_fill_ps 4 x 4 302-9 126 | its reach | yes (the crack fill's row, not this account's) |
| aura AURA_WORK | AURA_WORK 3042x1440, SCENE's depth | clear / colour 16.7; depth 20.9 / none | 8 VU draws (vu_np_lean_nd_ps, _a_ps, vu_early_lean_b_ps): 95 635 | 1 | no (the VU entries' own) |
| aura WORK0 | WORK0 408x128 | 0.2 / 0.2 | fx_aura_alpha_ps 45 696 | 126 (9 x 14) | weights in integers |
| aura FEED128 | FEED128 204x128 | 0.1 / 0.1 | fx_paste_ps 26 112 | 4 | yes |
| aura SCENE (the paste) | SCENE (the swap) 3042x1440 | none / colour 16.7 | fx_straight_aura_ps 4 367 206; fx_blend_ps 6 084 + 7 190 | 5 (4 FEED128, 1 SCENE) | yes: U and V, the bilinear, MODULATE, the As blend |
| aura FEED128 | FEED128 204x128 | 0.1 / 0.1 | fx_plain_ps 3 264 (rows 112-127) | 0 | no |
| aura ROWBOX | ROWBOX 204x1440 (RGBA16_UINT) | none / 2.2 | fx_aura_rows16_ps 293 760 | 16 | yes: 16 weighted taps and a division |
| aura FEED128 | FEED128 204x128 | 0.1 / 0.1 | fx_aura_sum_ps 22 848 | 13-14 | yes |

By the phone's known cost drivers:
- **Full-size fragments with integer arithmetic**: the paste, 4.37 M texels through
  fx_straight_aura_ps (the crack fill's 4.35 M is its own row). Everything else in lists 7-9 is
  under 0.3 M fragments a draw; the rows' pass reads every SCENE texel once (16 loads at each of
  its 0.29 M texels).
- **Full-size passes**: AURA_WORK's (16.7 MB stored, 20.9 MB of depth loaded) and the paste's
  (16.7 MB stored); the crack fill's pass (16.7 MB stored) is the crack fill's row.
- **Loads or stores nothing reads**: none. AURA_WORK's colour is read by the WORK0 sprite (its
  alpha), its depth load is the VU draws' Z test and is not stored; ROWBOX, WORK0 and FEED128 are
  each read by the next pass; FEED128 is read by the next picture.
- **Draws that change no pixel**: none found. Every draw of list 8 writes texels (the one with a
  single fragment shaded, vu_early_lean_b_ps, passes the early test on 1 308 samples).

On this picture the aura paste unit (`rd_aura_paste`) is on but draws the paste whole: its
`--stats` line says "0 split ..., 1 drawn whole (its source not proven alpha 0)", since the object
leaves alpha in rows all over AURA_WORK.

**A second stage 40 picture, no aura object drawn** (the opening run's deja vu capture at frame
11507; 81 draws, 19 passes, 2 copies). AURA_WORK holds only its clear, so the clear skip takes its
pass and WORK0 is drawn by fx_const_ps (45 696 shaded, alpha only); FEED128's paste (fx_paste_ps
26 112), the rows 112-127 clear (fx_plain_ps 3 264), ROWBOX (fx_aura_rows16_ps 293 760) and the
sum (fx_aura_sum_ps 22 848) are as above. The paste's source is now proven alpha 0 outside an
11-row band, so `rd_aura_paste` splits it: "1 split (1429 rows as the alpha alone, 11 band
rows)". The band is copied out of SCENE (3042x11), and the aura's SCENE pass loads and stores
SCENE with three draws: fx_sprite_ps 33 462 (the band through its copy), fx_const_ps 3 042 and
fx_const_straight_ps 4 343 976 (alpha only, colour write mask alpha). The crack fill's swap pass
before it is crack_straight_22_ps 4 353 624. The aura lean below takes 0 of 0 here: no paste
reaches fx_straight_aura_ps. The phone takes the split through the band because its profile's
tile class sets `RdProfile.auraBand`; lavapipe needs `ICO_RD_AURA_PASTE=band` as well as
`ICO_VK_FAKE_NO_DST=1` to take the same path (without it lavapipe draws the paste whole, "no local
read and no band's snapshot here"). On this picture the full-size cost in list 8 is
fx_const_straight_ps's alpha-only fill: no texel read, no integer arithmetic. No load or store
that nothing reads, and no draw that changes no pixel, was found here either.

## The aura's paste in floats

`port/render/rd_aura_lean.c` (`rd_aura_lean.h`), `port/shaders/post_lean.hlsl`
`fx_aura_lean_ps` (POST_LEAN=3, the ICO_FX_BLEND build).

**Why.** The account above leaves one full-size draw in lists 7-9 with integer texel arithmetic:
the paste drawn whole by fx_straight_aura_ps over 4.37 M texels. On the same phone the reduction's
draw lost about 3 ms when the same kind of integer arithmetic was written in floats
(`rd_reduce_float.h`). The lean entries of `rd_post_lean.c` cover the glow's paste and the motion
blur only for RGBAQ 128 (MODULATE the identity); the aura's paste draws RGBAQ 64 64 64 128 with
the As blend.

**What.** fx_aura_lean_ps keeps fx_straight_aura_ps's statements for the texel's position and
computes the GS bilinear, MODULATE with TCC by any RGBAQ, the blend `((Cs - Cd) As >> 7) + Cd`
with COLCLAMP, PABE and FBA in floats. Each step is exact: every value is an integer or a fraction
with a power-of-two denominator whose numerator is at most 65 025, and `floor` is the arithmetic
shift's rounding for either sign. `rd_fx_straight.c` still draws the split (the inside under a
scissor, fx_blend_ps beside it); only the inside's pipeline is swapped (`rd__aura_lean_pick`), so
the passes, the draws and the texels drawn are the same.

**Exact.** The start-up self-test is fx_straight_aura_ps's own (`rd__fx_straight_check_inside`):
the sprite drawn three times into one random destination (fx_blend_ps whole, the split with
fx_aura_lean_ps inside, fx_blend_ps whole again) at 3.75x3.214 and 2x, three forms (RGBAQ 64 64
64 128 with both clamps, PABE over REPEAT with As 200, FBA with As 77), every byte compared. On by
default where it passed; off for a start after a lost one (ICO_LOSS_ROW). `ICO_RD_AURA_LEAN=0|1|
sabotage` is the tests' word (no config key); sabotage gives the split's first band another RGBAQ,
so the check must refuse.

**Proof on the stage 40 picture** (lavapipe, the setting above): with ICO_RD_AURA_LEAN=0 and =1
the replay draws 191 draws in 19 passes both ways; the paste's pass shades 4 367 206 fragments by
fx_straight_aura_ps, then the same 4 367 206 by fx_aura_lean_ps, its two strips beside by
fx_blend_ps (6 084 and 7 190) both ways; the presented picture is byte for byte the same. The
module is 1 880 SPIR-V words against fx_straight_aura_ps's 2 042. Its price on the phone is not
measured yet: the rc bench's pair "the aura's paste drawn whole with its inside's arithmetic in
floats (fx_aura_lean_ps): on" and "...: off (fx_straight_aura_ps)" (`RD_BENCH_S_AURA_LEAN_ON`,
`_OFF`, the effects family, each counting the insides it drew in `rowReplaced`) is the measure.

**Lines.** Once a run: `rd: aura lean: self-test of fx_aura_lean_ps inside fx_straight_aura_ps's
split against fx_blend_ps whole: passed: N texels the same, M of them inside, ...`, the state line
`rd: aura lean: the aura's paste drawn whole with fx_straight_aura_ps's inside by fx_aura_lean_ps
(...): on (...)` and `rd: aura lean: the aura's paste's inside drawn by fx_aura_lean_ps in place
of fx_straight_aura_ps (N texels), frame F (reported once)`; the 10 s line `window: aura lean: T
of S of the aura's paste's insides by fx_aura_lean_ps (N texels), K kept by fx_straight_aura_ps
(why)`; the tool's `stats: aura lean on|off (self-test ...): T of S lean, N texels by
fx_aura_lean_ps`.

**Tests.** `rd_aura_lean` (CPU): every float step against the integers it stands for over every
value (the bilinear step over 256 x 256 x 16, MODULATE over 256 x 256, the blend over 256 x 256 x
256, PABE and FBA), the switch's words, the slot, the module in the table. `rd_aura_lean_ab`
(lavapipe): fx-vu-3086 (an aura object drawn, so the paste is drawn whole) at the Pixel 4 XL's
setting without the local read, the entry off, on and under sabotage: the same passes, draws and
bytes in every target the replay writes, every inside lean when on, none under sabotage with the
self-test refused.

## What is left in lists 7-9 without an exact cut here

- **The rows' pass in floats** (fx_aura_rows16_ps: 16 weighted taps and an integer division at
  each of 293 760 texels). Exact in floats (the weighted sum stays under 2^24; the division by a
  reciprocal with a one-step fix-up), unbuilt: the last fragment slot went to fx_aura_lean_ps, so
  it needs another entry retired first.
- **AURA_WORK's pass**: 16.7 MB stored and 20.9 MB of depth loaded for 95 635 fragments. The
  pass area cannot shrink it: the VU draws' coverage is known only to the GPU, and the clear
  covers the target. An exact smaller form needs a CPU bound of the aura object's draws.
- **The paste's rows outside the aura object**: where FEED128's alpha is 0 the paste writes SCENE's
  RGB unchanged and alpha 0 (`rd_aura_paste.c` draws those rows as the alpha alone when no aura
  object is drawn). With an object drawn, which rows hold alpha 0 is known only to the GPU.
