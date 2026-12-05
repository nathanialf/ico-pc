# The renderer's performance records, continued

The renderer's performance records continued from [RENDER_PERF.md](RENDER_PERF.md) (the repo keeps
every file under 256 KiB): the softening's decimation by bilinear pairs, by quads and at fixed
taps, the motion blur's forms, the scene without dual-source blending on the bench, the alpha-test
split by depth first, the scene's own fragments by lean entries and the crack fill's snapshot on
the bench.

## The softening's decimation by bilinear pairs

`port/render/rd_aa0_pairs.c` (`rd_aa0_pairs.h`), `port/shaders/sprite.hlsl` `sprite_above1x`
(`DF_A1X_PAIRS`). The softening's first sprite draws SCENE (W x 512 GS) into AA0 (W/2 x 256, at
scale 1). Above 1x that draw takes the area box (`DF_ABOVE1X`): at the Pixel 4 XL's 3.75 x 3.214
texels a GS pixel an AA0 texel covers 7.5 x 6.43 of SCENE's texels, 8 or 9 taps across by 7 or 8
down, each loaded, its weight in 32nds of a texel and the rows rounded in integers (per row
R' = (16 R + Dx / 2) / Dx, then (sum(wy R') + 8 Dy) / (16 Dy)). The rc bench measured the step at
10.0 ms a picture there (not drawn) and 9.6 ms by one bilinear tap (the picture changes).

**The form.** Inside a row every tap but the two ends weighs 32, so two neighbours of weight 32
add 32 (a + b): one hardware bilinear tap at their shared edge returns their mean, and 510 times
it is a + b. Pairs are taken along x alone: a 2 x 2 tap would add two rows before each row's own
rounding, which the box does not, so the quarter of the fetches a 2 x 2 form would take is not
the same sum. On the build host's model (random bytes, every fifth and third phase) a texel at the
Pixel 4 XL's steps takes 41 fetches by pairs where the box takes 63 loads. TEXFMT RGBA32 only, a
pair inside the texture on a row inside it; every other tap loaded as before.

**Exact only where the filter is.** The sum is the box's when the filter returns the pair's mean
to better than half an 8-bit level. Vulkan leaves the filter's arithmetic to the device; a filter
that rounds the mean to 8 bits gives a + b - 1 or + 1 for an odd sum, and the CPU model
(`rd_aa0_pairs`) bounds that at one level of AA0 on every channel (each row's R' moves by at most
16 x 32 x pairs / Dx, under 8.5 of its 16ths). So it is gated: the start-up self-test draws a
frame of its own (SCENE in stripes about a texel wide, each its own colour, then the decimation
into AA0 at their real sizes) with the pairs off and on and reads AA0 whole: on must draw the
pairs, off must not, every channel within 1 level (`RD_A0P_GATE_LEVELS`).

**Where.** On in a release and a release candidate alike (`RD_AA0_PAIRS_DEFAULT`, the owner's
ruling), held until the self-test passes; the device table's `AA0_PAIRS` asks for it too (no row
sets it, [DEVICE_TABLE.md](DEVICE_TABLE.md)); off for a start after a lost one. It changes the
draw only where the softening's AA0 is drawn in one pass by the pairs entry or `sprite_a1x_ps`:
where the rows (two steps) or the fixed taps take the decimation, those are drawn and the pairs'
flag is not read; its draws in play are the `a1x forms` 10 s line's "by the pairs entry". `ICO_RD_AA0_PAIRS=0|1` is
the tests' switch ([TESTING.md](TESTING.md)). Lines: `rd: aa0 pairs: asked, held until its start-up
self-test passes (the build's default, on in a release): ...`, `rd: aa0 pairs: on (self-test passed: N of
WxH texels of AA0 differ, the largest by 1 level; SCENE WxH at SxS, the gate 1)` or `rd: aa0
pairs: off for the run (self-test failed at texel ...)`, once `rd: aa0 pairs: the softening's SCENE
into AA0 (WxH) drawn with the box's whole-weight neighbours on x by bilinear pairs (reported
once)`. The rc bench prices it the other way: "the softening's AA0 read of SCENE by loads alone
(not bilinear pairs)". Tests: `rd_aa0_pairs`, `rd_aa0_pairs_ab`

## The softening's decimation by bilinear quads

`port/render/rd_aa0_quads.c` (`rd_aa0_quads.h`), `port/shaders/sprite.hlsl` `sprite_a1x_quads`
(`sprite_a1x_ps` alone: `sprite_ps` is unchanged). What a fragment of the softening's SCENE into AA0
fetches at the Pixel 4 XL's setting (3.75 x 3.214 texels a GS pixel, an AA0 texel 7.5 x 6.43 of
SCENE's texels): the area box by loads, 62.8 loads on average (8 or 9 across by 7 or 8 down, each
TEXA'd and weighted in 32nds); with the x pairs above, about 41 fetches. The rc bench priced the
step at -5.7 ms a picture (not drawn), -5.4 ms by one bilinear tap (the picture changes) and +2.2
ms by loads instead of pairs.

**The form.** Inside the box every texel but the end rows' and columns' weighs 32 on both axes.
Where two rows of weight 32 are inside the texture they are summed together: a 2 x 2 block of
whole-weight texels by one hardware bilinear tap at its centre corner (1020 times its value the
four's sum), an end column's two texels by one tap between the rows (510 times it their sum), the
rest loaded; a row alone keeps the x pairs. The two rows' sum is rounded once,
(16 (R0 + R1) + Dx / 2) / Dx, where the box rounds each row (R0' + R1'). About 28 fetches an AA0
texel at the phone's steps (the CPU model), against 63 loads and 41 by pairs.

**Within a level, not the box's bytes.** One rounding for two rows is within a sixteenth of a
level of two, and a filter that rounds a quad's mean to a level moves the four's sum by up to 2.
The CPU model (`rd_aa0_quads`) holds every channel within one level of the box at every phase of
the phones' steps and a sweep, on random images and single-texel stripes of 0 and 255, with the
mean exact, floored, ceiled or rounded and with each axis's lerp truncated or rounded in turn (an
8-bit fixed-point filter); about one texel in 400 is apart with the exact mean, one in four with a
rounded one. AA0 is then blurred into AA1, magnified and laid over SCENE at LERP FIX, so a level
of AA0 is at most a level of the composites' source. Gated as the pairs are: the start-up
self-test draws the same frame of its own with the quads off (the box by loads, the pairs off) and
on, AA0 read whole: on must draw the quads, off must not, every channel within 1 level
(`RD_A0Q_GATE_LEVELS`). It needs `sprite_a1x_ps` to draw the decimation; `sprite_ps` reads the
word for nothing and keeps the pairs or the loads.

**Where.** Off by default everywhere: on the Pixel 4 XL the rc bench priced the quads 7.2 to 7.6
ms a picture slower than the pairs and loads they replace (four play frames, the self-test passed,
11520 of 256x256 texels of AA0 a level apart), though they fetch fewer texels. A release reads the device table's `AA0_QUADS`, which no
row sets ([DEVICE_TABLE.md](DEVICE_TABLE.md)); a release candidate (`RD_AA0_QUADS_BENCH`,
`ICO_RC_TOOLS`) runs the self-test where nothing turned the quads off, so the bench's priced row can
draw them; off and not tested for a start after a lost one. `ICO_RD_AA0_QUADS=0|1|sabotage` is the
tests' switch ([TESTING.md](TESTING.md)). Lines: `rd: aa0 quads: off (its self-test still run for
the bench's priced row) (the build's default: it priced slower than the pairs on the Adreno 640):
...` (`asked, held until its start-up self-test passes (...)` where asked), `rd: aa0 quads: off by
default, the bench's priced row may draw it (self-test passed: N of WxH texels of AA0 differ, the
largest by D level; SCENE WxH at SxS, the gate 1)` (`on (self-test ...` where asked) or `rd: aa0
quads: off for the run (self-test failed at texel ...)`, once `rd: aa0 quads: the softening's SCENE
into AA0 (WxH) drawn with the box's whole-weight 2 x 2 blocks by bilinear quads (reported once)`.
The rc bench's row: "the softening's AA0 read of SCENE by bilinear quads (priced: within a level)"
("... without bilinear quads (pairs and loads)" where they are asked). Tests: `rd_aa0_quads`,
`rd_aa0_quads_ab`, `rd_aa0_quads_sabotage`.

**What the phone measured.** The Pixel 4 XL's rc bench with the quads on (four play frames, SCENE 3040x1440;
the step 14.5 to 15.7 ms a picture not drawn with the quads on, 13.7 to 15.4 by one bilinear tap):
the quads off (the pairs and loads) -7.2 to -7.6 ms, so the quads cost more than the pairs though
they fetch fewer texels. The row "by sprite_ps (not its own entry)" read -6.1 to -7.2 on the same
frames: the bench's sprite_ps leaves the lean entry and with it the quads (they are
`sprite_a1x_ps`'s alone, `rd__aa0_quads_due` asks for `rd__a1x_hw_on`), so that row drew sprite_ps
with the pairs, and against the quads row on each frame it puts the lean entry with the pairs -0.1
to 1.2 ms ahead of sprite_ps with the pairs: the slower draw was the quads' path, not the entry.

What the code says, from DXC's SPIR-V of the three forms alone (entries of a probe file with the
axes as `sprite_above1x` computes them, the build's flags) and of the module, at the phone's play
(its log: SCENE 3042 x 1440 at 3.75 x 3.214 into AA0 408 x 256, two GS texels an AA0 texel: steps
240 x 206 in 32nds, 8 or 9 taps across by 7 or 8 down):

| form | fetches an AA0 texel (model) | inner-loop steps a 64-lane wave (model) | inner loop: instructions, conditional branches | fetch sites in the inner loop |
|---|---|---|---|---|
| loads | 63.2 | 72 | 179, 15 | 1 load |
| pairs | 40.9 | 48 | 289, 26 | 1 sample, 1 load |
| quads | 27.5 | 30 | 550, 47 | 3 samples, 3 loads, in five arms |

The model steps a wave of AA0 texels (8 x 8 or 16 x 4) through the loops in lock step, a step's
fetch issued once where any lane takes its arm: the quads issue 36 fetch instructions a wave
against the pairs' 48 and run fewer row divisions. So on a machine that runs
the SPIR-V's control flow as written, the quads do less in every count the code holds. The
module: `sprite_a1x_ps` was 7132 words (287 blocks, 3 loops) without the quads and 10972 (474
blocks, 5 loops) with them, the same in every draw whether the quads are on or not. What the code
does not hold is the Adreno compiler's machine code; three explanations fit the numbers and none is
proven: (1) registers: the larger body raises the module's register count and with it lowers the
waves the GPU keeps in flight, which a step bound by fetch latency pays in full (a whole-module
cost: the lean entry's lead over sprite_ps with the pairs read 1.4 to 1.7 ms on four of five
frames of a run whose module had no quads, -0.1 to 1.2 on the four frames of the run with them, a
weak sign); (2) the five arms flattened into predicated code, so
every step issues all six fetches (30 x 6 against the pairs' 48 x 2 is about the 2:1 the phone
measured, but the same reading of the pairs' two arms would put them behind the loads, and the
phone priced the loads alone 1.2 to 2.2 ms slower than the pairs on four of five frames); (3) the instruction cache, the inner loop twice the pairs'. The forms are now
one entry each ("One entry a form" below), and their rows on one frame say which of these the
phone pays.

**Forms not built.** The hardware's own downsample (a linear blit, in stages) takes 2 x 2 texels
an output texel at each stage: at 3.75 x 3.214 no chain of such stages is the box, and a detail
one texel wide is counted at full weight, halved or missed by where it falls. A two-stage form
(SCENE into a target at half its size by one bilinear tap at each 2 x 2 block's centre corner,
then the box over that target at half the steps) is not the box twice rounded: the box's edges lie
at `2 c16 - step32 / 2` in 32nds of a texel, so in every AA0 texel an edge cuts a 2 x 2 block whose
two halves the box weighs differently and the block's mean weighs alike. The build host's model
(the box against that form, the mean rounded or floored, at the phone's steps 239 and 240 x 206
and 380 x 161) puts AA0 5 to 7 levels apart on random pictures and up to 10 on stripes a texel
wide (52 to 64 of 64 texels apart): it fails a one-level gate on most pictures, and the gate is
what the self-test would hold it to. A separable two-pass box through a narrow target (as the
aura's `rd_aura_box.c`: the box's row sums into an RGBA16_UINT target AA0's width by SCENE's
height, then AA0 summing them) is the box's bytes. Its fetches (about 408 x 1440 x 8.5 in the
first pass, 5.0 million, and 408 x 256 x 7.4 in the second) were the reason it was not built; the
phone's numbers above take that reason away (the quads cut the fetches and cost more), but they do
not make the form cheaper either: its first pass runs the box's row loop, the same loop with its
weights' branches, at 587 k fragments (more loop steps a picture than the pairs' single pass), and
adds a pass and 4.7 MB stored and loaded. The fixed taps test the same question (does the time
follow what a fragment does between its fetches?) in one pass and no new target; the two-pass
form is the next step if their row says the loop is the cost and their own window is not cheaper.

## One entry a form

`port/render/rd_a1x_form.c` (`rd_a1x_form.h`), `port/shaders/sprite.hlsl` `sprite_a1x_form_ps`
under `ICO_A1X_FORM`.

**Why.** `sprite_a1x_ps` held the loads, the pairs, the quads and the fixed taps as run-time arms
of one module: 7132 SPIR-V words with the loads and pairs, 10972 with the quads, 21844 with the
fixed taps, the same module in every draw whether an arm ran or not. On the Pixel 4 XL the
10972-word module drew the step 6 to 7 ms slower than the general `sprite_ps`, where the
7132-word one had drawn it faster: a draw's cost on that GPU follows the module it is drawn
through, not only the path its fragments take.

**What.** Each form its own entry, the others' code absent, the box's kind a constant (so the
kernels' other branches fold away), and `sprite_a1x_ps` back to the loads and pairs it had. The
pipeline key picks the entry: `rd__a1x_form_note` (`rd_pixel_plan.c`, the DrawCB final) picks the
form of a draw `sprite_a1x_ps` takes into AA0 with TEXFMT RGBA32, both TEXA clamps and the box on
both axes, and `rd_a1x_hw.c`'s turn binds that entry's twin. The order: the fixed taps where they
are on and the draw's steps are an entry's; the quads where they are on; else, where the forms are
on, the pairs entry for a DrawCB with `DF_A1X_PAIRS` and the loads entry otherwise; else
`sprite_a1x_ps`. DXC's SPIR-V with the build's flags:

| entry | words | instructions | blocks | conditional branches | loops | fetches |
|---|---|---|---|---|---|---|
| `sprite_ps` (the general screen entry) | 11558 | 2783 | 461 | 169 | 4 | 5 loads, 12 samples |
| `sprite_a1x_ps` (loads and pairs as arms) | 7132 | 1724 | 287 | 103 | 3 | 2 loads, 7 samples |
| `sprite_a1x_loads_ps` | 2564 | 597 | 81 | 28 | 2 | 1 load |
| `sprite_a1x_pairs_ps` | 3587 | 841 | 124 | 44 | 3 | 2 loads, 1 sample |
| `sprite_a1x_quads_ps` | 4453 | 1047 | 161 | 59 | 2 | 3 loads, 3 samples |
| `sprite_a1x_fixed_240x206_ps` | 6592 | 1318 | 50 | 18 | 0 | 72 loads at immediate offsets |
| `sprite_a1x_fixed_239x180_ps` | 6074 | 1220 | 50 | 18 | 0 | 63 |
| `sprite_a1x_fixed_380x161_ps` | 7010 | 1397 | 50 | 18 | 0 | 78 |

(each `_nodual` twin about 80 words more). The fixed-taps entries have more words than the loops
(their loads are written out) but no loop and the fewest blocks and branches of all.

**Exact.** Every entry's statements are `sprite_a1x_ps`'s on that path (the quads' their own, held
to one level by `rd_aa0_quads.c`). The start-up self-test (`rd__a1x_form_selftest`, after
`sprite_a1x_ps`'s) draws a random source at the phone's three logged steps (240 x 206: 3060x1440
into 408x224, its play at 3.75x3.214; 239 x 180: 3042x1440 into 408x256, its 3.725x2.871; 380 x
161: 3040x1286 into 256x256, its title), three bands (the decimation's state, DECAL, an alpha test
with a TEXA word), five arms: `sprite_a1x_ps` with the loads, `sprite_a1x_ps` with the pairs, the
loads entry, the pairs entry, the case's fixed-taps entry. The loads entry and the fixed taps must
give the first arm's bytes, the pairs entry the second's, at every texel; an entry that differs is
not bound for the run. Drawn through the entry's own pipeline, so a pass is the path run on the
device. Sabotage: `ICO_RD_A1X_FORM=sabotage` draws the loads entry's arm at the next step down,
`ICO_RD_AA0_FIXED=sabotage` each case through another case's fixed-taps entry.

**Where.** The loads and pairs entries on in a release and a release candidate
(`RD_A1X_FORM_RC_DEFAULT`) where the self-test passed (the device table's `A1X_FORMS` also asks for
them, no row sets it: [DEVICE_TABLE.md](DEVICE_TABLE.md)); off for a start after a lost one. The fixed taps and the
quads keep their own switches. Lines: `rd: a1x forms: asked, held until its start-up self-test
passes (the build's default, on in a release): ...`, `rd: a1x forms: self-test: the loads entry passed:
N texels the same as sprite_a1x_ps's at steps 240x206, 239x180 and 380x161, three forms each; the
pairs entry passed: ...; the fixed taps at 240x206 passed: ..., at 239x180 ..., at 380x161 ...`,
`rd: a1x forms: on (self-test of the loads and pairs entries passed)`, once a form `rd: a1x forms:
the softening's SCENE into AA0 (408x256, steps 240x206) drawn by sprite_a1x_fixed_240x206_ps, frame
F (reported once a form)`, 10 s `window: a1x forms: N of the softening's SCENE into AA0: L by the
loads entry, P by the pairs entry, Q by the quads entry, X by the fixed taps (240x206 a, 239x180 b,
380x161 c), G by sprite_a1x_ps`. Tests: `rd_a1x_form_ab`, `rd_a1x_form_sabotage`.

**The bench's rows**, one switch each (`rd__a1x_form_force`: the form for every draw it can take),
each against the frame's baseline: "the softening's SCENE into AA0 by sprite_a1x_loads_ps
(priced)", "... by sprite_a1x_pairs_ps (priced)", "... by sprite_a1x_quads_ps (priced: within a
level)", "... by sprite_a1x_fixed_<steps>_ps, the frame's steps' entry (priced)", "... by
sprite_a1x_ps, every form a run-time arm (priced)", and "the softening's SCENE into AA0 by sprite_ps
(not its own entries; priced)". On one frame each row less the pairs entry's row prices that form
against the pairs, and the sprite_a1x_ps row the one module of arms against the entries.

## The softening's decimation at fixed taps

`port/render/rd_aa0_fixed.c` (`rd_aa0_fixed.h`): the switch of the fixed-taps entries above.

**The form.** The box by loads, every tap loaded and weighted as the loads form does it, over a
window of a fixed size at immediate offsets from one base texel (`Load` with a constant offset:
SPIR-V's OpImageFetch with ConstOffset, GLSL's texelFetchOffset), the rows written out: no loop, no
branch and no address arithmetic between the loads. One entry for each of the Pixel 4 XL's logged
steps, the steps, the window and the divisors constants: 240 x 206 in 9 x 8 taps (its play), 239 x
180 in 9 x 7, 380 x 161 in 13 x 6 (its title); other steps take the loops. Offsets -6 .. 6 across
and -4 .. 3 down, inside Vulkan's guaranteed -8 .. 7. The window loads more than the loop (72 for
63 at the play's steps): its texels outside the box weigh 0.

**The same bytes.** A texel's weight is its overlap with the box's `[lo, hi)` (0 outside it). Where
the box's first texel would put the window past the texture's edge, the window moves inside the
texture and the edge texel's cell reaches to minus or plus infinity: under both TEXA clamps (which
the CPU requires) the loads form adds each tap past the edge at the edge texel with its own weight,
and those weights sum to that overlap. So each row's sum, its rounding `R' = (16 R + Dx / 2) / Dx`
and the column's `(sum(wy R') + 8 Dy) / (16 Dy)` are the loads form's integers at every fragment,
from one body with no branch. `rd_aa0_fixed` holds it on the CPU (every phase, sample points past
every edge, random images and stripes, each entry); the self-test above on the device.

**Where.** On in a release and a release candidate (`RD_AA0_FIXED_RC_DEFAULT`) where the three
entries passed the self-test (the device table's `AA0_FIXED` also asks for it, no row sets it);
off and not tested for a start after a lost one. `ICO_RD_AA0_FIXED=0|1|sabotage` is the tests'
switch ([TESTING.md](TESTING.md)). Lines: `rd: aa0 fixed: asked, held until its start-up self-test
passes (the build's default, on in a release): ...`, `rd: aa0 fixed: on (self-test passed: the entries at
240x206, 239x180 and 380x161 the same bytes as sprite_a1x_ps's loads, three forms each)` or `rd:
aa0 fixed: off for the run (self-test failed at texel ... (the entry at 240x206))`, once `rd: aa0
fixed: the softening's SCENE into AA0 (WxH) drawn with the box's taps at fixed offsets, frame F
(reported once)`, 10 s `window: aa0 fixed: N of the softening's SCENE into AA0 drawn with the box's
taps at fixed offsets (the run: R)`. Tests: `rd_aa0_fixed`, `rd_aa0_fixed_ab`,
`rd_aa0_fixed_sabotage`.

**The softening's composites and AA1.** A composite onto SCENE (`sprite_reduce_ps`, or the fold
into the reduction where it applies) takes one hardware bilinear sample of AA0 or AA1 a fragment,
and AA0 into AA1 is at scale 1 (one sample a fragment): one fetch a fragment each, nothing to
take away by a kernel. The rc bench priced the composites at -1.2 to -2.4 ms (not drawn) and
AA1's pass at +0.2 to -0.6 ms.

## The softening's decimation in two steps

`port/render/rd_aa0_rows.c` (`rd_aa0_rows.h`), `port/shaders/aa0_rows.hlsl`.

**What the read does on the Pixel 4 XL.** Its play draws SCENE (3042 x 1440 at 3.75 x 3.214, Full
pixel's crop of 9 texels) into AA0 (408 x 256) by one sprite through
`sprite_a1x_fixed_240x206_ps` (the 10 s line `window: a1x forms: N of the softening's SCENE into AA0:
... N by the fixed taps (240x206 N, ...)`): 104,448 fragments, each 72 loads at immediate offsets
(a 9 x 8 window around a box of 7.5 x 6.44 texels), 7.5 M loads a picture, each SCENE texel read
about once, in its own pass on AA0 after SCENE's pass ended (SCENE is the draw's texture). The
release candidate bench: the decimation not drawn -4.9 ms (play3) and -6.3 (hall43); the same draw by one
bilinear tap -4.6 and -4.8; the composites not drawn -1.6 and +0.4; the fixed taps against the
loops +3.7 and +1.5 (loads), +1.1 and -0.2 (pairs). So the cost is the loads a fragment, not the
pass, the target or the composites (measured). Why 72 loads a fragment over 0.1 M fragments cost
about 5 ms is inferred, not measured: neighbouring AA0 texels' windows start 7.5 and 6.4 texels
apart, so at every one of the 72 loads the four lanes of a 2 x 2 quad (and a wave's lanes) read
texels in different cache lines; a texture unit that serves a quad's lanes at about one line a
clock then takes about four clocks a load where neighbouring texels take one.

**The form.** The box is a row sum rounded per SCENE row, then a column sum of the rounded rows
(every form of `sprite_a1x_form_ps`): `R'(c, y) = (16 sum(wx_c[k] SCENE(x_k, y)) + Dx / 2) / Dx`,
`t = (sum(wy[j] R'(c, y_j)) + 8 Dy) / (16 Dy)`, and R' depends on AA0's column c and SCENE's row y
only. Pass A (`aa0_rows9_ps` or `aa0_rows13_ps` behind `fx_rect_vs`) draws R' for every AA0
column and SCENE row into ROWS (RGBA16F, AA0's width x SCENE's height: 408 x 1440, 4.7 MB):
9 loads a texel at immediate offsets, a quad's lanes on two adjacent rows. Then AA0's own draw is
turned to `aa0_col8_ps` or `aa0_col13_ps` (the decimation's key with that fragment entry, a form
of `rd_a1x_form.c`), which reads its column of ROWS at immediate offsets: 8 loads a texel at the
play's steps, a quad's lanes on adjacent columns. No loop, no branch on a DrawCB word: the rows'
modules are one block (SPIR-V: 1,719 and 2,227 words), the column's 50 blocks of
`sprite_a1x_fixed_240x206_ps`'s texture function and outputs (2,626 and 3,204 words, the fixed
entry 6,592). Windows: 9 across up to 257 32nds, 13 up to 385; 8 down up to 225, 13 up to 385.

**The same bytes.** R' <= 4080, so R' - 2040 is an integer of at most 2040 in size, which a half
float holds exactly; the column adds it back. The column's y (its c16y from the interpolated UV,
the box, the weights, the clamp) is `sprite_a1x_form_ps`'s, statement for statement, in the same
draw. The x of column c comes from the CPU: `c16x(c) = (A + B c) >> 14`, A and B fitted
(`rd__aa0_rows_fit`) to the reference's own sample point, `floor(16 W uv(c) + 0.5)` with uv(c) the
sprite's U interpolated at the column's centre through `gs_uv_norm`'s words (DrawCB tex.z and
scale.z; the column draw checks them at its note) and W SCENE's width, at every column the sprite
covers: equal, and the argument at least 1/32 of a 16th from a rounding edge, so no rounding of the
GPU's interpolation can move it; else the draw is refused and drawn in one pass. At the phone's
3.75 the sample points are whole 16ths (`120 c - 99`), half a 16th from an edge; at the title's
5.9375 a quarter. ROWS is bound at t2, the DATE snapshot's slot (a dummy in this draw), and SCENE
stays at t1: a draw the column does not take reads SCENE as before. `rd_aa0_rows` holds the two
steps against the box of `above1x_ref.c` on the CPU; the start-up self-test against `sprite_a1x_ps`
on the device (`aa0 rows`, after the glow straight's check): three cases (the phone's play with its
crop, the title's 380 x 180, a tall 224 x 308), three DrawCB forms each, byte for byte, the rows
drawn with A and B the fit gives for the case's own sprite; sabotage draws them one sample point
on.

**Where.** On in a release and a release candidate (`RD_AA0_ROWS_DEFAULT`) behind its self-test
(no device-table column); off for a start after a lost one.
`ICO_RD_AA0_ROWS=0|1|sabotage|leak` is the tests' switch ([TESTING.md](TESTING.md)). Not drawn in two
under a bench row forcing another form, `sprite_a1x_ps` off, the one-tap row, DATE, a texture other
than SCENE's colour, AA0 scaled or cropped, a jittered frame, steps no window holds, a refused fit.
Lines: `rd: aa0 rows: asked, held until its start-up self-test passes (the build's default, on in a
release): ...`, `rd: aa0 rows: on (self-test passed: N texels the same as sprite_a1x_ps's box at
steps 240x206, 380x180 and 224x308, three forms each)` or `rd: aa0 rows: off for the run
(self-test failed at texel ...)`, `rd: aa0 rows: ROWS 408x1440 made (RGBA16F, 4.5 MB)`, once `rd:
aa0 rows: the softening's SCENE into AA0 (408x256, steps 240x206) drawn in two passes, ROWS
408x1440 by aa0_rows9_ps then aa0_col8_ps, frame F (reported once)`, once a reason `rd: aa0 rows:
the softening's SCENE into AA0 drawn in one pass: <reason>, frame F (reported once for this
reason)`, 10 s `window: aa0 rows: N of the softening's SCENE into AA0 in two passes (ROWS WxH), M
in one (...)` and `window: a1x forms: ... N by the column over its rows`; `--stats` `stats: aa0
rows on (self-test ...): N decimations in two passes, M in one (...)`. The rc bench's row `the
softening's SCENE into AA0 in one pass by its form's entry (not its rows into ROWS, then its
column: aa0_rows_ps, aa0_col_ps)` (exact, the picture check) prices the two steps against the
fixed taps on the same frame. Tests: `rd_aa0_rows`, `rd_aa0_rows_ab`, `rd_aa0_rows_sabotage`,
`rd_aa0_rows_later_checks`; the other AA0 forms' A/B tests hold `ICO_RD_AA0_ROWS=0`.

**The later checks.** Once this check passed, the column takes the decimation before every other
form (`rd_a1x_form.c` `rd__a1x_form_note`), and the aa0 pairs' and quads' start-up checks run after
it (`rd_start_checks.h`). Their arms hold the two steps off (`rd__aa0_rows_hold_begin`, the force
given back after) and refuse where the two steps still drew an arm's decimation: `rd: aa0 quads:
off for the run (self-test failed: the decimation drawn in two steps in its arms, not by the quads
(the two steps not held off for this check)): ...`. Without the hold a release candidate's quads
check found no quad drawn ("the quads not drawn as asked (0 draws with them on, 0 off)") and the
pairs' check passed with both arms drawn by the column, the pairs never tested.
`ICO_RD_AA0_ROWS=leak` is that mutant: `rd_aa0_rows_later_checks` requires both checks to pass
under `=1` and to refuse under `=leak`.

## The aura's rows at fixed taps

`port/render/rd_aura_rows.c` (`rd_aura_rows.h`), `port/shaders/aura_rows.hlsl`.

**What the aura draws on the Pixel 4 XL's play.** In the first room in play (the release
candidate's log, stage 3) `staticBlur.c`'s `auraInspireAfter` (mode 2) draws, a picture: AURA_WORK
into WORK0 and WORK0 into FEED128 (small targets; AURA_WORK holds only its clear, read as its
colour by `rd_const_read.c`); the paste over SCENE split by rows (`rd_aura_paste.c`: rows 0-1428 as
the alpha alone by `fx_const_straight_ps`, 3042 x 1428 texels with the colour mask A, the other 11
rows as the paste through a copy of them; the 10 s line `aura paste: 257 drawn as the alpha alone
(11.0 band rows each)`); SCENE into FEED128 by the area box in two passes (`rd_aura_box.c`: ROWBOX
204 x 1440 by `fx_aura_rows_ps`, each texel a row of 15 or 16 SCENE texels at the step 480 32nds,
then FEED128's sum by `fx_aura_sum_ps`, 204 x 128); FEED128 into WORK0. The bench's floor rows put
lists 8-9 at +5.6 ms there (A with lists 3-7 against A with lists 3-9, six frames agreeing). The
rows pass is the one draw that reads all of SCENE, and it reads it through a loop: 85 SPIR-V
blocks, 30 conditional branches, a loop whose count is the column's (the census tool's counts).

**The form.** `fx_aura_rows16_ps` and `fx_aura_rows24_ps` draw the same R' (`(16 R + Dx / 2) /
Dx`) into the same ROWBOX texel in the same pass, through the same key but for the fragment entry,
the same DrawCB and FrameCB: the column's sample point from `fx_pixel_gs` and `fx_sprite_su` as
`fx_aura_rows_ps` computes it, the box's left edge from it, then 16 (or 24) loads at immediate
offsets from one base texel (two bases for 24), each texel weighted by its clamped overlap with the
box. No loop and no branch on a position or a texel (the three left choose on DrawCB words); 8
blocks (3,263 and 4,241 words). Windows: 16 up to a step of 481 32nds (the Pixel 4 XL's play: 480),
24 up to 737 (the PowerVR phone's Auto: 590).

**The same bytes.** `fx_aura_rows_ps` sums each tap i of the box at `fx_axis_x(first + i)`; under
CLAMP on x with the TEX0 size at least the texture's width plus the crop's texels, that address is
`clamp(first + i, 0, W - 1)`, so the sum is, per texture texel t, t's bytes times the overlaps of
every cell the clamp moves onto t: the clamped weight. The window, placed at `clamp(lo >> 5, 0, W -
WX)`, holds every such t (a box of S 32nds touches at most `floor((S + 30) / 32) + 1` texels). The
integers are the same, so R' is. Columns outside the sprite are written too (the reference
discards them); the sum pass reads only the columns it covers, which the reference wrote. The gate
(`rd__aura_rows_why`, on the DrawCB's words): the box (a step above 64 32nds) within the window,
CLAMP on x, `aux1.z >= W + ceil(scale.z W) + 1` (the TEX0 size against the texture and its crop),
an RGBA32 source (TEXA leaves it as it is), a texture at least the window wide. `rd_aura_rows`
writes both paths out in C and compares them; the start-up self-test (`aura rows`, after the aa0
rows check) draws ROWBOX three times on the device (`fx_aura_rows_ps`, the fixed entry,
`fx_aura_rows_ps` again) at the Pixel 4 XL's play (GS 816 at 3.75 with the crop of 9: step 480),
the PowerVR phone's Auto (512 at 4.617: 590) and an edge case (256 at 2 with U three GS texels past
both ends: 262), and compares every texel; sabotage moves the fixed arm's U by a GS texel.

**Where.** On in a release and a release candidate (`RD_AURA_ROWS_DEFAULT`) behind its self-test
(no device-table column); off for a start after a lost one.
`ICO_RD_AURA_ROWS=0|1|sabotage` is the tests' switch ([TESTING.md](TESTING.md)). Lines: `rd: aura
rows: asked, held until its start-up self-test passes (the build's default, on in a release): ...`, `rd:
aura rows: on (self-test passed: N texels of ROWBOX the same as fx_aura_rows_ps's at steps 480, 590
and 262, windows 16 and 24)` or `rd: aura rows: off for the run (self-test ...)`, once `rd: aura
rows: the aura's SCENE into ROWBOX by fx_aura_rows16_ps (the box of 480 32nds, 16 loads a texel at
immediate offsets), frame F (reported once)`, once a reason `rd: aura rows: the aura's SCENE into
ROWBOX kept fx_aura_rows_ps: <reason>, frame F (reported once for this reason)`, 10 s `window:
aura rows: N of M reads of SCENE into ROWBOX at fixed taps (A by fx_aura_rows16_ps, B by
fx_aura_rows24_ps), K by fx_aura_rows_ps (...)`; `--stats` `stats: aura rows on (self-test ...): N
reads at fixed taps (...), K by fx_aura_rows_ps (...)`. The rc bench's row `the aura's SCENE into
ROWBOX by fx_aura_rows_ps (not its fixed taps, fx_aura_rows16_ps, fx_aura_rows24_ps)` (exact, the
picture check) prices the fixed taps against the loop on the same frame. Tests: `rd_aura_rows`,
`rd_aura_rows_ab`, `rd_aura_rows_sabotage`.

## The aura's alpha into WORK0 at fixed taps

`port/render/rd_aura_alpha.c` (`rd_aura_alpha.h`), `port/shaders/aura_alpha.hlsl`.

**What the aura draws when an aura object is on screen.** In most rooms AURA_WORK holds only its
clear and the sprite of `staticBlur.c`'s `reduceCopyAlphaChannelOfWork1ToWork0` (AURA_WORK into
WORK0's rows 0-111, MODULATE with TCC by RGBAQ (0, 0, 0, 128), Cs As + Cd) is drawn untextured in
the clear's colour (`rd_const_read.c`). Where an aura object is drawn into AURA_WORK (stage 40's
deja vu scene: twelve skinned meshes and three grids at the picture's size with SCENE's depth bound;
the fixtures `fx-vu-3086`, `fx-vu-1985`, `fx-water-13782`), the sprite reads AURA_WORK above 1x and
the fx plan draws it as the premultiplied add (flags `0xA079`: TEXTURED, TCC, LINEAR, both clamps,
ABOVE1X, OUT_PREMUL). `fx_paste_ps` refuses ABOVE1X, so it is drawn by `fx_frame_ps`, the general
module (18,110 words, 814 blocks, five loops): on the Pixel 4 XL the area box of 240 x 411 32nds
(7.5 x 12.9 AURA_WORK texels) through two nested loops at each of WORK0's 45,696 texels. The
phone's log over that frame: `window: paste: 562 pastes by fx_paste_ps of 1124, 562 kept on
fx_frame_ps (562 a flag fx_paste_ps holds otherwise (above 1x, ...))`. On that frame lists 8-9 add
15.1 ms on the floor staircase (3.8 on stage 45's worst picture, which has no aura object); the
sprite's share of it is not measured (the bench row below prices it).

**The form.** `fx_aura_alpha_ps` draws the same sprite with the same key but the fragment entry,
the same DrawCB, FrameCB and pass. RGBAQ's RGB 0 makes MODULATE's RGB `(t * 0) >> 7 = 0` and the
premultiplied term `fx_premul` writes 0 (the add's A and B are Cs or 0), so `fx_frame_ps` writes
(0, 0, 0, a) and the pipeline's add leaves the destination's RGB; the entry computes a alone: the
column and row sample points from `fx_pixel_gs`, `fx_sprite_su` and `fx_sprite_sv` (the reference's
statements), the box's edges from them, then 9 x 14 loads of the alpha at immediate offsets from one
base texel, each texel weighted on each axis by its clamped overlap with the box, the rows' rounding
`(16 R + Dx / 2) / Dx`, the column's `(sum + 8 Dy) / (16 Dy)`, MODULATE's `min((t A) >> 7, 255)` and
FBA's bit. No loop, 126 fetches with constant offsets, 10 blocks, one branch on the position (the
coverage's discard) and the sample point's three on DrawCB words (10,221 words). It adds no draw, no
pass, no vertex and no instance: one module and one pipeline.

**The same bytes.** Under CLAMP on both axes with the TEX0 sizes at least the texture and its crop,
`fx_axis_x` and `fx_axis_y` are `clamp(c, 0, n - 1)`, so the reference's row sums t's alpha times
the overlaps of every cell the clamp moves onto t (the clamped weight), and its column adds each
row's R' once for every tap row the clamp moves onto it, with that tap's weight: the row's clamped
weight. The window, placed at `clamp(lo >> 5, 0, n - N)` on each axis, holds every texel with a
weight (a box of S 32nds touches at most `floor((S + 30) / 32) + 1` texels: 9 for S <= 257, 14 for
S <= 417). The gate (`rd__aura_alpha_why`): the premultiplied add's start-up key with
`fx_frame_ps`, TEXTURED, TCC, both clamps, ABOVE1X and OUT_PREMUL set, only LINEAR and FBA besides,
MODULATE, RGBAQ's RGB 0, an RGBA32 source without an alpha test, the box on both axes within the
window, `aux1.z >= W + ceil(scale.z W) + 1`, `aux1.w >= H`, a texture at least 9 x 14.
`rd_aura_alpha` writes both paths out in C and compares them at random steps, sample points and
sizes and texel by texel at the phone's geometry; the start-up self-test (`aura alpha`, the table's
last) draws WORK0 three times on the device (`fx_frame_ps`, the entry, `fx_frame_ps` again) at the
Pixel 4 XL's geometry (GS 816 at 3.75 x 3.214 with the crop of 9: steps 240 x 411), at 2x (128 x
256) and an edge case (UV three GS texels past the texture on both axes: 134 x 304), three DrawCB
forms each, with the pipelines of both made before anything is drawn, and compares every byte;
sabotage moves the entry's U by a GS texel.

**Where.** On in a release and a release candidate (`RD_AURA_ALPHA_DEFAULT`) behind its
self-test (no device-table column); off for a start after a lost one.
`ICO_RD_AURA_ALPHA=0|1|sabotage` is the tests' switch ([TESTING.md](TESTING.md)). Lines: `rd: aura
alpha: asked, held until its start-up self-test passes (the build's default, on in a release): ...`, `rd:
aura alpha: on (self-test passed: N texels of WORK0 the same as fx_frame_ps's at steps 240 x 411,
128 x 256 and 134 x 304, three forms each)`, or `rd: aura alpha: off for the run (self-test failed
...)` or `held for the run (self-test not run: ...)`; once `rd: aura alpha: the aura's AURA_WORK into
WORK0 by fx_aura_alpha_ps (the box of 240 x 411 32nds, 9 x 14 loads a texel at immediate offsets),
frame F (reported once)`; once a reason `rd: aura alpha: a premultiplied add above 1x kept
fx_frame_ps: <reason>, frame F (...; reported once for this reason)`; 10 s `window: aura alpha: N of
M premultiplied adds above 1x by fx_aura_alpha_ps (the aura's AURA_WORK into WORK0 at fixed taps),
K kept on fx_frame_ps (A off, B key, C flags, D colour, E TEXA or alpha test, F steps, G sizes, H
pipeline)`, printed in a block with such a sprite unless every one was kept for the unit being off; `--stats` `stats: aura alpha on
(self-test ...): N of M premultiplied adds above 1x by fx_aura_alpha_ps, K kept on fx_frame_ps (S
steps, C colour)`. Where the entry takes the sprite, the paste's own line does not count it. The
rc bench's row `the aura's AURA_WORK into WORK0 by fx_frame_ps (not its fixed taps,
fx_aura_alpha_ps)` (exact, the picture check) prices the entry against the general module on the
same frame; on a frame without an aura object it changes nothing. Tests: `rd_aura_alpha`,
`rd_aura_alpha_ab`, `rd_aura_alpha_sabotage`.

## The pause menu's draws by their own entries

`port/render/rd_menu_lean.c` (`rd_menu_lean.h`), `port/shaders/menu_lean.hlsl`.

**What the paused picture adds.** On the Pixel 4 XL's bench a paused picture of the first room is
about 23 ms dearer than the same scene in play, and the floor rows put all of it at list 11 (the
row that passes over lists 11 and 12 but the reduction against the frame whole). List 11 of the
paused frame, read from its dump: the dim (the whole frame black at As 76, LERP As: 4.38 Mpx of
SCENE, `sprite_straight_flat_ps`), two bands of a 512 x 256 RGBA8 image at one UV (815 x 68 and
815 x 58 GS pixels: 1.13 Mpx, `sprite_ps`), the menu's words (17 sprites of two sheet textures of
3072 x 1536, the strips' scale 3: 0.86 Mpx, `font_sheet_ps`), a black box (0.48 Mpx, flat) and the
brightness step every picture draws. In play list 11 holds the step and the dim at As 0 alone. List
11 draws on SCENE after the softening's composites, so the softening is drawn in its own pass, not
folded into the reduction (the log's `soft fold` line counts these pictures under `SCENE or an AA
target touched between the composites and the reduction`), and the log's per-pass time puts the
composites and list 11 together in that pass. Of those draws two go through general modules:
`sprite_ps` (11,558 SPIR-V words, 461 blocks, 4 loops) and `font_sheet_ps` (17,783 words: the 1x
sheet's 14 x 10 grid of gathered coverage beside the scaled strip's path, chosen at every pixel by
a DrawCB word). On the same phone one full-target draw by the largest general module costs tens of
milliseconds in a pass and blend where a minimal straight-line entry costs about a millisecond.

**The form.** `menu_tex_ps` is `sprite_ps`'s textured path for one DrawCB form: the vertex colour
rounded, the sampler's texel (`gs_sample` with neither the GS's levels nor nearest), MODULATE with
TCC, the outputs (447 words, one block). `menu_sheet2_ps`, `menu_sheet3_ps` and `menu_sheet4_ps`
are `font_sheet_ps`'s scaled strip at one scale each: the same bilinear read of four sheet
texels, each from `sheet_scaled` with the scale a constant (its divisions by it), then MODULATE
with TCC (3,357 words, one block: one gather and four loads a pixel). Each `_nodual` twin takes the
two-pass blend's pass bits from the DrawCB as `sprite_comp_ps_nodual` does.

**The same bytes.** The gate (`rd__mlean_case`) takes a key of the softening composite's form
(`rd__soft_hw_key_ok`: the plain build or its `_nodual` pass, Z ALWAYS without a write or no
depth, the mask whole or the two-pass pair, RGBA8, single-sampled triangles of a screen program,
no DATE, stencil or alpha-test split) whose fragment slot is `sprite_ps`'s or `font_sheet_ps`'s,
and a DrawCB whose flags of the ones `sprite_ps` reads are TEXTURED and TCC alone (no DECAL, DATE,
FBA, PABE, FIX factor, premultiplied or Cd*FIX output, GS levels, nearest, above-1x kernel, planes,
AA1 or fades fold), no alpha test; for `sprite_ps` an image (a target's view is the reduction's,
the softening's and the shadows' lean units' draw) of RGBA32 texels (TEXA leaves them); for
`font_sheet_ps` a strip scale of 2 or more read from the same DrawCB word the shader reads (above
4 the shader draws at 4). For such a draw every statement the entry runs is the general entry's,
in its order, on the same values. A note waits for the bind of its command's pass (the flat
entry's way); the bind takes the entry where no lean unit turned it. `rd_menu_lean` holds the gate
on the paused frame's forms and its refusals; the start-up self-test (`menu lean`, after the
aura's rows; its modules made there) draws nine bands over a random destination three times
(the general modules, the entries, the general modules again) at the Pixel 4 XL's 3040 x 1440 and
at 2x through the screen planner's passes on the device: a random RGBA8 image at the menu's one UV,
magnified with Gouraud colours and minified, and a random sheet of 3072 x 1536 at scales 2, 3 and
4 in the paused frame's style and another, and compares every byte; sabotage gives the entries'
first band another vertex colour.

**Where.** On in a release and a release candidate (`RD_MENU_LEAN_DEFAULT`) behind its
self-test; off for a start after a lost one. `ICO_RD_MENU_LEAN=0|1|sabotage` is
the tests' switch ([TESTING.md](TESTING.md)). The twins of the start-up set's keys of the form are
made with it once the self-test passed. Lines: `rd: menu lean: the pause menu's textured screen
draws by their own entries (...): asked, held until its start-up self-test passes (a release
candidate's default)`, then `on (a release candidate's default; self-test passed: N texels the same
as sprite_ps's and font_sheet_ps's, 4 entries, at 3040x1440 and 2x)` or `off for the run (...;
self-test ...)`; once an entry `rd: menu lean: a textured screen draw drawn by menu_sheet3_ps,
frame F (command C; reported once)`; once a reason `rd: menu lean: a textured screen draw kept
sprite_ps or font_sheet_ps: <reason> (frame F, command C; reported once for this reason)`; 10 s
`window: menu lean: N of M textured screen draws of sprite_ps and font_sheet_ps by their own
entries (A by menu_tex_ps, B by menu_sheet2_ps, C by menu_sheet3_ps, D by menu_sheet4_ps), K kept
(...)`; `--stats` `stats: menu lean on (self-test ...): N of M drawn by their own entries (...);
kept: ...`. The rc bench's row `the pause menu's textured draws by sprite_ps, font_sheet_ps (not
menu_tex_ps, menu_sheet*_ps)` (exact, the picture check), offered where list 11 draws, prices the
entries against the general modules on the same frame. Tests: `rd_menu_lean`, `rd_menu_lean_ab`,
`rd_menu_lean_sabotage`.

## The motion blur's forms

`port/render/rd_mblur_forms.c` (`rd_mblur_forms.h`), `port/shaders/fx_sprite.hlsl`
`ICO_FX_MB_FORMS` (`fx_mblur_forms_ps`; `fx_mblur_ps` itself is unchanged).

**What a fragment of the motion blur does** (`fx_mblur_ps`, the Pixel 4 XL's setting: SCENE
3040x1440, DISPLAY 3040x1440 at 3.725 x 6.43 texels a GS texel, the sprite's flags 0x1099: MODULATE
with RGBAQ 128, TCC, LINEAR, REPEAT, ABE, the destination read; TEXA word 0x100, FIX 36): the
coverage test (two float divides by the scale); U and V by the GS's divide (`gs_div_trunc_rcp`,
twice); the GS bilinear's four taps, each column and row addressed by `fx_axis`, which under
REPEAT with the TEX0 size at the scale no power of two (1024 x 3.725 = 3815 across, 512 x 6.43 =
3291 down) is two integer modulos an axis call, eight a fragment, and a clamp each; four Loads of
DISPLAY, four TEXA expansions, `gs_bilerp`; the texture function; one Load of the snapshot (the
swap's old colour) at the fragment's own texel; the GS's LERP FIX blend in integers; the write.
Five fetches. The rc bench on the Pixel 4 XL: the draw not drawn (its swap kept) -11.0 ms, DISPLAY read nearest
(one load, not four) -3.65 ms (-2.0 and -2.4 on two other frames), the general entry
(`fx_sprite_ps`) +15.5 to +19.6 ms.

**The forms**, per draw by DrawCB `aux0[0]` (`RD_MBF_*`), each for the fragments whose four taps
are inside the texture and the TEX0 size (every texel of the motion blur at the phone's setting
but its last column and row; the others take `fx_mblur_ps`'s own path):
- **Direct taps** (`RD_MBF_DIRECT`): `fx_axis` is the identity there under CLAMP and REPEAT alike,
  so the eight modulos and the clamps are left out; the same four Loads. Exact by construction;
  on by default wherever the module is made and its self-test passed. Five fetches.
- **Two hardware taps** (`RD_MBF_TWO`): each of the two rows by one bilinear tap at the row's centre
  and x + 0.5 + fu / 16: the exact lerp a + (b - a) fu / 16 has a fraction that is a whole number of
  sixteenths, so its floor after 1/32 of a level is the GS's step `a + (((b - a) fu) >> 4)`
  wherever the device's filter is within 1/32 of a level of it; the down step in integers as the
  GS's. The same bytes where that precision holds, which the self-test checks byte for byte (its
  gate is 0 levels). Two fetches of DISPLAY (one where fv is 0) and the snapshot's: three. On in a
  release candidate behind the self-test; a release reads the device table's `MBLUR_TWO_TAPS`,
  which no row sets.
- **One hardware tap** (`RD_MBF_ONE`): the four taps by one bilinear tap at x + fu / 16, y + fv /
  16. The GS truncates each of its three steps, so its value lies in (r - 2, r] of the exact r;
  floor(r - 0.375) is within a level of it, and where a fraction is 0 the floor after 1/32 of a
  level is the GS's own; with the texture function and the blend the gate admits (RGBAQ at most
  128, LERP FIX at 128 or less, no PABE over an RGBA32 alpha) a level of the texel is a level of
  SCENE at most. Within one level (`RD_MBF_ONE_GATE_LEVELS`), held by the self-test. One fetch of
  DISPLAY and the snapshot's: two. Off by default: the rc bench's priced row.
Both hardware forms need an alpha that filters (TEXFMT RGBA32, or RGB24 under a TEXA without AEM:
TA0 on every tap) and LINEAR.

**One entry a form.** Each form also builds alone (`ICO_FX_MB_FORM`: the form word a constant, so
the other forms' arms and the rc bench's NO_DST and NO_TEX fold away): `fx_mblur_direct_ps` (the
default), `fx_mblur_two_ps`, `fx_mblur_one_ps`. `rd__mblur_forms_pipe` binds the entry of the
draw's word (`rd__mblur_forms_fs_of`: the direct taps alone, with two taps, with one), and
`fx_mblur_forms_ps` only for the bench's NO_DST and NO_TEX rows; the self-test draws each form arm
through the entry play binds for its word; the direct taps' key joins the start-up set. DXC's
SPIR-V: `fx_mblur_ps` 5425 words (185 blocks, 66 conditional branches), `fx_mblur_forms_ps` 7972
(284, 105), `fx_mblur_direct_ps` 6822 (248, 90), `fx_mblur_two_ps` 6299 (217, 79),
`fx_mblur_one_ps` 6195 (217, 79). Each keeps `fx_mblur_ps`'s own path for the fragments its taps
leave (the last column and row), which is most of its size.

**Not built, and why.**
- The snapshot's read against the copy the swap makes: the swap makes no copy (SCENE's colour and
  its snapshot change places), and the GS's `((Cs - Cd) FIX >> 7) + Cd` needs Cd at the fragment.
  Without the local read Cd reaches the fragment only from the snapshot or through the
  fixed-function blend, which rounds where the GS floors: that form exists (`rd_mblur_pass.c`,
  the constant blend in the open pass), fails its gate on the shown picture after the later
  effects, and priced +43.8 to +49.6 ms on the Pixel 4 XL.
- The draw restricted to where the history differs, or to the GS draw's own pixels: the game's
  sprite covers the whole frame (corners a quarter pixel before pixel 0), and in the swap form the
  swapped colour holds nothing until the draw writes every texel, so no texel can be left out; in
  the copy form a fragment that writes Cd unchanged still runs to know it.
- Per-fragment work that a vertex or a constant could hold: U, V and their fractions depend on each
  texel's GS coordinate through floors (not linear across the triangle), so a vertex cannot
  interpolate them exactly; the direct taps take the addressing's modulos out, the largest
  integer work.

**What the phone measured of the direct taps.** The rc bench on the Pixel 4 XL priced "the motion
blur by fx_mblur_ps (not fx_mblur_forms_ps ...)" at -1.5 to +2.8 ms on four frames: no measurable
gain from the modulos taken out. The SPIR-V says no compiler folded them for it: `fx_mblur_ps`
holds 12 OpSRem in six `gs_wrap_repeat` sites, two each, every one dividing by a size read from
DrawCB (a run-time value, so no division by a constant), behind a uniform branch on that size
being a power of two (taken at no phone size: 3815 and 3291 are not), and the operand is the
fragment's own coordinate (nothing to hoist out of the fragment). The bilinear's four sites (x0,
x1, y0, y1) run: 8 remainders a fragment. So the null result says the remainders are not what the motion blur's
fragment waits on there (its four DISPLAY loads priced -3.4 to -4.2 ms, its draw -6.7 to -7.5 not
drawn), not that a driver had removed them; why the Adreno hides them is not in the code. The
direct taps stay on (the same bytes).

**The bench's rows.** "the motion blur by fx_mblur_ps (not fx_mblur_forms_ps: its taps by their
general addressing, four loads)" (exact), "the motion blur's DISPLAY by four loads (not two
hardware taps)" or "... by two hardware taps, one a row (the same bytes)" (exact: the picture check
holds it), "the motion blur's DISPLAY by one hardware bilinear tap (priced: within a level)".
Lines: `rd: mblur forms: the motion blur's forms by fx_mblur_forms_ps: direct taps on (...);
two hardware taps on (...); one hardware tap off (...)`, `rd: mblur forms: self-test at WxH
(SCENE's own size) and three more cases, five bands each: direct taps passed: N of M texels apart,
the largest by 0, the gate 0; ...` (a release draws only the arms of the forms it asks for, the
direct taps alone by default: the others say `not run: not asked for, its arm not drawn`, and with
no form asked nothing is drawn; a release candidate draws every arm, so its bench can turn on a
form the start did not ask for), once a form `rd: mblur forms: the motion blur drawn by
fx_mblur_forms_ps with two hardware taps of DISPLAY, frame F (flags 0x1099, TEXA word 0x100, FIX
36, form word 0x3; reported once a form)`; 10 s `window: mblur forms: N motion blurs by
fx_mblur_forms_ps of M by fx_mblur_ps (T with two hardware taps of DISPLAY, O with one)`;
`--stats`: `stats: mblur forms direct on (self-test ...), two taps on (self-test ...), one tap off
(self-test ...): R motion blurs by fx_mblur_forms_ps of S; the run: ...`. Tests:
`rd_mblur_forms`, `rd_mblur_forms_ab`, `rd_mblur_forms_sabotage`.

## The motion blur's three gathers

`port/render/rd_mblur_gather.c` (`rd_mblur_gather.h`), `port/shaders/fx_mblur_gather.hlsl`
(`fx_mblur_gather_ps`: an entry of its own, compiled alone with `ICO_FX_MBLUR=1` over
`fx_sprite.hlsl`'s functions; no run-time arm of another module, `fx_mblur_ps` and
`fx_mblur_forms_ps` unchanged).

**What the draw is, at the Pixel 4 XL's sizes.** DISPLAY is the window-size picture (3040 texels
across for the GS's 816, its rows for the GS's 224 at full height), read through the GS bilinear
at one DISPLAY texel a SCENE texel: no magnification. Down, row y of SCENE reads rows y and y + 1
of DISPLAY at every row (the V step of half a GS row times DISPLAY's 6.43 texels a GS row against
SCENE's 3.21), with the fraction fv from the GS's 1/16 quantisation, 7 to 15 and never 0, so every
fragment needs both rows. Across, the column is x - 3 to x (SCENE 3042 wide) or x - 1 and x
(3040), stepping 0, 1 or 2 from one column to the next, with fu taking every value (3042) or 0, 1,
2, 14 and 15 (3040: 0 in 26 % of the columns). Each axis's values come from that axis's coordinate
alone, through floors of the GS's 12.4 positions. A fragment of the forms' direct taps does the
coverage (four float divides by the scale, floors, four compares), U and V (two
`gs_div_trunc_rcp`), the inside checks, four fetches of DISPLAY with their conversions and TEXA,
`gs_bilerp`, the texture function, one fetch of the snapshot, the LERP FIX blend and the write:
five fetches. The rc bench on the Pixel 4 XL (play frames of about 60 ms): the draw alone 6.7 to
7.5 ms; without DISPLAY's four loads -3.5 to -4.2; without the snapshot's load -1.7 to -4.6;
DISPLAY nearest (one load) -2.1 to -2.5; the eight integer modulos the direct taps took out
measured nothing: the fetches, not the arithmetic, are the draw's cost. The forms' two and one
hardware taps failed their self-test there (the largest difference 127 levels), so the phone draws
the direct taps.

**The gathers.** The four taps of a fragment inside the texture and the TEX0 size by
`GatherRed`, `GatherGreen` and `GatherBlue` at the corner the four share ((x + 1, y + 1) over the
texture's size: half a texel from any other footprint, so each gather returns exactly those four
texels of its channel whatever the sampler's filter, as `font.hlsl`'s `sheet_cov4`), each channel
k / 255 back to k as the loads are, then TEXA and `gs_bilerp`: the same texels and the same
integers, so the same bytes by construction; every other fragment takes `fx_sprite_texel`. Three
fetches of DISPLAY, none filtered, and the snapshot's: four. Only for an RGB24 texel
(`rd__mblur_gather_gate`: its alpha is TEXA's, read from the RGB alone, so no fourth gather),
LINEAR, textured: the motion blur's TEXA word 0x100. It takes the draw where `fx_mblur_ps` took it
or the direct taps alone would draw it (`fx_mblur_direct_ps`, or `fx_mblur_forms_ps` where that
entry is not made; the forms' hardware taps and the rc bench's words keep theirs): the gathers
first where their self-test passed, else the direct taps' entry, else `fx_mblur_ps`. The entry: 5396 SPIR-V words, 1183 instructions, 108 blocks, 34
conditional branches, 9 switches, 6 `OpImageFetch` and 3 `OpImageGather` over all its paths
(`fx_mblur_ps`: 4473 words, 969 instructions, 77 blocks, 25 branches; `fx_mblur_forms_ps`: 6509,
1425, 133, 43). Held byte for byte against `fx_mblur_ps` by its start-up self-test (five bands, at
SCENE's own size, the Pixel 4 XL's 3042 x 1440, a 2x target and 1x). On in a release candidate
(`RD_MBLUR_GATHER_RC_DEFAULT`); a release reads the device table's `MBLUR_GATHER`, which no row
sets; off for a start after a lost one; `ICO_RD_MBLUR_GATHER=0|1|sabotage` the tests' switch.

**Not built, and why.**
- The weights and addresses in the vertex stage or per row as an affine function: neither axis is
  affine in the screen position (the column steps 0, 1 or 2, the fractions jump through the GS's
  floors), so no interpolated attribute holds them exactly.
- A per-column and per-row table of (column, fu) and fv: exact, but it trades the coverage and
  U/V arithmetic, which measured nothing, for one or two more fetches a fragment.
- One gather of all four texels through a 32-bit integer view of DISPLAY (R32_UINT): one fetch
  for four, exact, but DISPLAY would have to be a mutable-format image listing a format of
  another class, which on Qualcomm's drivers can cost it its framebuffer compression for every
  pass that writes or reads it; the bench cannot price that.
- Sharing taps between the 2 x 2 fragments of a quad (a quad's two rows read the same columns):
  it needs the quad in uniform control flow, which the edge fragments' path breaks, and saves no
  more fetches than the gathers.
- The snapshot from a copy the crack fill or DATE took that frame: those copies are older than
  SCENE at the motion blur (the glow's paste and the crack fill's held draw write SCENE after
  them), so not the same bytes; and the swap makes no copy (its pass loaded 0.0 MB on the Pixel 4
  XL: the log's perf classes line, "colour 0.0/16.7 MB loaded/stored").

**The bench's row** (exact): "the motion blur's DISPLAY by four loads in its other entry (not
fx_mblur_gather_ps's three gathers)" where the gathers are on (a release candidate: its delta the
gathers' entry's worth against `fx_mblur_forms_ps`'s direct taps), "... by three gathers in
fx_mblur_gather_ps (not four loads)" where they are off; offered where its self-test passed and
neither of the forms' hardware taps is on. With the gathers on, the forms' "by fx_mblur_ps" row is
not offered (the gathers would take its draw too) and the rows without DISPLAY's or the snapshot's
read name the forms' entry they are drawn in. Lines: `rd: mblur gather: the motion blur's DISPLAY
by three gathers in its own entry (fx_mblur_gather_ps, the same bytes as fx_mblur_ps): on (a
release candidate's default; self-test passed: 0 of N texels apart)`, `rd: mblur gather: self-test
at WxH (SCENE's own size) and three more cases, five bands each: passed: 0 of N texels apart`,
once `rd: mblur gather: the motion blur drawn by fx_mblur_gather_ps (DISPLAY by three gathers),
frame F (flags 0x1099, TEXA word 0x100, FIX 36; in place of fx_mblur_forms_ps's direct taps;
reported once)`; 10 s `window: mblur gather: N motion blurs by fx_mblur_gather_ps (DISPLAY by three
gathers) of M it could take`; `--stats`: `stats: mblur gather on (self-test passed: ...): R of S in
the last replay, D of T in the run`. Tests: `rd_mblur_gather`, `rd_mblur_gather_ab`,
`rd_mblur_gather_sabotage`.

## The scene without dual-source blending on the bench

`port/render/rd_nodual_bench.c` (`rd_nodual_bench.h`). Every device should draw the same lean
form, and that form must not depend on dual-source blending. A device with the feature (the
Pixel 4 XL's Adreno 640, the Pixel 10 Pro Fold's PowerVR) draws the scene's blended draws and the
shadow composites in one pass through it; a device without it (the Mali-G52) draws each LERP and
Cd*FIX + Cs in two passes (`rd_pipeline.c` `rd__expand_no_dual`: a colour pass, then an alpha pass)
and has three ways of its own to draw fewer of them: the one-pass blend
([PIPELINES.md](PIPELINES.md#the-one-pass-blend)), the composites' alpha passes not drawn
([above](RENDER_PERF.md#the-composites-alpha-passes-not-drawn)) and the fast pixel build
([PIPELINES.md](PIPELINES.md#the-fast-pixel-build)). None of these was ever timed on a GPU other
than the reporter's. The rc bench's candidates (`rd_bench.c` `rd_bench_candidates`; every rc
build runs the bench with nothing to set) hold six rows that draw the kept frame in the two-pass
form on a device that has the feature, each timed on the same frame against the dual-source
baseline:
- "the scene without dual-source blending: two passes, every alpha pass drawn": the two-pass
  blend alone (every pair in two passes, every composite's alpha pass drawn, every VU pass through
  `vu_ps_nodual`);
- "... the one-pass blend on": with the one-pass blend's plain class and the shadow composites in
  one pass (`rd_onepass_comp.h`);
- "... the alpha passes not drawn where proven": with the alpha drop;
- "... the fast pixel build on": with the fast pixel build;
- "... the one-pass blend, alpha drop and fast build on": the three together, the form the Mali
  draws where its checks pass;
- "... the one-pass blend on without the screen draws' and the fog's pairs": the one-pass row with
  those pairs in two passes ([PIPELINES.md](PIPELINES.md#the-one-pass-blend),
  `rd_onepass_screen.h`): its row against the one-pass row prices them;
- the three together less one form each, each against the three-together row its form's worth:
  "..., list 0's two-pass passes by vu_np_ps_nodual (not the lean entries' two-pass role builds)"
  (offered where those are made and tested here: the lean entries' self-test's arm under the
  two-pass blend in a release candidate; "The scene's own fragments by lean entries" below), "...,
  code 36's cuts and kicks drawn apart in two passes" (`rd_op_admit`,
  [PIPELINES.md](PIPELINES.md#the-one-pass-blend)) and "..., a screen pair a lean entry's form
  matches in two passes" (the screen draws' rule before, `rd__ops_bench_lean_old`).
Each way is priced on and off under the two-pass blend (its row against the first), and the whole
form against the baseline. Every row is exact: the two forms are made to give the same bytes, so
the picture check holds each row to the baseline's picture, and a row that differs on a real GPU
is a finding (its count, box and both pictures in the bench's folder).

**What a row sets**, between replays with the render and submit threads idle as every bench
switch: `g_rd.noDual` (the planner splits the pairs, the command memo keys on it, every key turns
to its `*_nodual` entry), the twins' applicability (`rd__nd_bench_nodual`, so the fast build's
pass rule runs on a device with the feature), each way on or off, and once a run the modules a
start leaves out on such a device, each where its dual-source build was made:
`sprite_reduce_ps_nodual` (the reduction's and the softening's own entry), `sprite_flat_ps_nodual`
(the untextured screen draws' entry) and the `_nodual` builds of the softening's SCENE into AA0
(`sprite_a1x_ps`, its forms and fixed taps, and aa0 rows' columns). Without the last the rows drew
AA0 in one pass where a device without the feature draws aa0 rows' two: one draw and one pass
fewer than that device on fx-cards-189. Every other `*_nodual` module is made at every start; the composites' own entry keeps `sprite_ps_nodual` on every class but the Mali's, as a
device of that class without the feature would. The pipelines are made by the bench's untimed
replay of each variant and its warm-ups (the one-pass blend's in the draw, the fast build's at the
next replay's start, waited for), never in a timed replay. After the row every state is the one it
found (a background fault in between leaves that way off for the run, as play's).

**What is not as on a device without the feature.** The three ways run without their start-up
checks (as the tests' `ICO_RD_ONEPASS=plain` and `ICO_RD_VU_FASTPS=1`): the picture check on the
frame is their check. No mark is written, no probation counted, and the in-play judge and its
ledger rows never see the rows. The two-pass builds made for the rows draw under the self-tests
their dual-source builds passed. The discard-free twins stay as the run has them (off on such a device:
their clipper check measures the device's clipper at the start, which no bench row repeats), and
the native draw's pairs go to one pass under the one-pass rows without the native draw's own
check's one-pass arm (as under `ICO_RD_ONEPASS=plain`).

**Never drawn on hardware before the rows** (each is first drawn by the rows on the owner's
phones): the two-pass blend on an Adreno or a PowerVR GPU; the two-pass blend with the local read
(the PowerVR phone, "fx local read on": the fog, the motion blur and the aura read SCENE in its open
pass while the pairs before them draw in two passes); the one-pass blend, the one-pass composites,
the alpha drop and the fast pixel build on either; `sprite_reduce_ps_nodual`, `sprite_flat_ps_nodual`
and the AA0 entries' `_nodual` builds on either. The host
test draws each of them on lavapipe.

**Offered** on a Vulkan device whose features have dual-source blending, with the fixed-function
blend and the two-pass blend not already in force (a device that fell back to it after the blend's
self-test has nothing to compare); never on a start after a lost one (the loss ladder,
`ICO_LOSS_ROW`, logged once: `rd: bench rows without dual-source blending: not offered for this
start (the loss ladder: ...)`); each way's row only where that way may run in this start (not off
for the run, not switched off by its test switch). The first row applied logs `rd: bench rows
without dual-source blending: the two-pass blend of a device without the feature drawn on this
one, which has it (...)`; the fast build's modules `rd: fast pixel build: trying it: ... for the rc
bench's rows without dual-source blending (no mark)`.

**Reading it.** Each row's timed line is `bench: frame F | <row> | P passes, D draws, T triangles
| picture ... ms | GPU ... ms | ... | +X ms against the baselines (...)`, and after the picture
check `bench: frame F | <row> | candidate: picture ... against the baseline's ... | pictures
compared N, differing M`. The draws column says how many draws the two-pass blend added and each
way took back; the picture and GPU columns are what the device measured. When a row ends, its
counts a replay (`rd_nodual_count.h`) are said once a row and frame, again where they change:
`rd: bench rows without dual-source blending: <row>: R replays, a replay: D draws (two-pass
entries: colour passes C, alpha passes A, one-pass carries O, single passes S; other modules X);
pairs: VU P (in one pass Q, N of them native draws'; kept two-pass: fused f, ...), shadow
composites ..., screen draws ..., the fog ...; composites' alpha passes not drawn K of L (...);
modules: vu_np_ps_nodual colour c alpha a one o single s, ...`. The pairs are counted where the row
has the one-pass blend off too (by their proof's reason, a pair it would take as "class not in
use"), so the plain row says what the two-pass form drew and the other rows what each way took
back and why the rest stayed; the modules are the ten that drew the most draws a replay, each
by role. `rd_replay_tool --stats` prints the run's as `stats: two-pass blend in force: the run:
...`. The draws counted are those recorded through `rd__replay_draw` after a bind through
`rd__set_pipeline` (every pipeline bind goes through it). What the rows cannot say: the Mali's own
cost (another GPU) and the twins' share. Test:
`rd_nodual_bench_ab_local`, `rd_nodual_bench_ab_plain`
([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

## The alpha-test split by depth first

`port/render/rd_zfirst.c` (`rd_zfirst.h`). Every VU draw of list 0 is drawn under the game's state
for its world: the alpha test GREATER 0x60 with AFAIL FB_ONLY, Z GEQUAL and the Z write. Where the
alpha plan ([above](RENDER_PERF.md#performance-notes), `rd_alpha_plan.c`) cannot prove a draw's alpha on one
side of the reference, the planner draws it as two passes, each with the discard
(`rd_pipeline.c` `rd__plan_screen_draw_ex`): pass 1 the passing pixels with the depth test, the Z
write and the colour; pass 2 the failing pixels with the depth test and the colour, no Z write. pass 1
discards and writes Z, so the GPU tests its depth after the pixel shader and shades every pixel the
triangle covers, hidden or not.

**The form.** The same draw as three passes: A, pass 1 with its colour masked (the passing pixels'
depth alone: the same entry, discard and Z write); B, pass 1 without the alpha test and without the Z
write (every pixel's colour where the depth test passes against the depth A left, no discard, so
the depth can be tested before the pixel is shaded); C, pass 2 as it is. B's pipeline is pass 2's; A's is
pass 1's with the colour mask 0.

**Why the bytes are the same**, for a draw with no blending, ZTST GEQUAL or ALWAYS and the same
colour mask in both passes (FB_ONLY): A writes the depth pass 1 writes (Zf). Under GEQUAL every passing
fragment is at Zf or behind it; the last passing fragment at Zf passes every test before it, and
after it no fragment passes, so it is pass 1's last writer. B tests against Zf: of the passing
fragments only those at Zf pass, in the same order, so the same one is B's last. B also writes the
failing fragments at Zf or nearer; C, after B as pass 2 after pass 1, writes them again against the same
Zf in the same order, so where one passes C's last write is the pixel's in both forms, and where
none does B wrote none. Under ALWAYS pass 1's last writer is the last passing fragment, pass 2's the last
failing one; B writes every fragment and C the failing ones again: the same. `rd_zfirst_test`
models a pixel over every sequence of up to four fragments at four depths and every start depth
(18720 sequences): no difference under GEQUAL or ALWAYS; under GREATER (a tie at Zf keeps pass 1's
first writer, B's last) and without C, differences. Refused, each counted: a blended split (B
would blend the failing pixels twice), masks that differ (RGB_ONLY, ZB_ONLY), another depth test,
a destination read, the exact blend's modes, the GS state as shader data, DATE. A and B rasterise
the same triangles twice through the same vertex entry, so their depths must be the same at every
pixel: the start-up self-test draws that on the device.

**Without dual-source blending** the form takes only splits without blending, which are one pass
each there too, so the same three passes; B has no alpha test, so the discard-free twins
([PIPELINES.md](PIPELINES.md#the-discard-free-twins)) may take it where their other conditions
hold. A blended split there is four passes (each of pass 1 and pass 2 a colour and an alpha pass,
`rd__expand_no_dual`), which the form leaves as they are.

**The count**, on every device with the form on or off: each VU draw's plan says whether it is an
alpha-test split, why (its As range not known, 0..255; or known and on both sides of the
reference) and whether the form takes it. The 10 s line `window: alpha splits: S of D VU draws
split in two by the alpha test (U with As not known (0..255), B with As known on both sides of the
reference); depth first off: T drawn by it, E it takes (the rc bench's row) (refused: blended b,
RGB or Z only on failing f, depth test z, path p)`; `rd_replay_tool --stats`: `stats: alpha splits
...`. On the real frames kept on the build machine (32 dumps, 2238 VU draws of list 0, read
offline) the alpha plan's arithmetic proves 2029 of them one pass and leaves 209 split, every one
by a texture whose own alphas lie on both sides of 0x60; the line says what the phone's frames do.

**The self-test** (`rd_vuprepass_selftest.c`, after the native draw's check): SCENE at its start
size cleared; the world's state with an 8 x 8 RGBA32 texture of random colours whose alphas lie in
0..128; two prelit meshes in both windings whose triangles overlap each other and themselves at
several depths, one pair coplanar, one tilted through the others; then an untextured quad over the
target at a depth between them with the Z write off, so a depth one arm wrote and the other did not
shows in the colour. Drawn with the form off and on, SCENE read whole: the same bytes, the on
arm's splits taken, the off arm's none. Its pipelines are released after it.

**Defaults**: off in play; in a release candidate the self-test runs at start-up and the rc bench
prices the form by an exact row, "list 0's alpha-test splits by depth first: ..." (the picture
check holds it to the baseline's bytes), offered where the self-test passed and the frame has list
0's alpha-tested draws. Off and not tested on a start after a lost one (`ICO_LOSS_ROW`).
`ICO_RD_ZFIRST=0|1|sabotage` (the tests' word, no setting). The bench also prices the alpha plan
off ("the alpha plan off: no draw made one pass by its As range (priced)"): what its proofs save,
and by the row's draw count how many draws they take on the phone's frames; priced because the
native draw's forms read the same As range and some are held to a gate, not to the bytes.

**Not built**: one draw whose fragment writes colour for every pixel and depth for the passing
ones. A depth write controlled per fragment cannot leave the stored depth where the fragment fails
(the shader would need the stored depth, a read of the depth attachment this path does not have),
and a depth that fails the test drops the colour too; sample-mask and alpha-to-coverage forms are
not the GS's arithmetic. The bench's "list 0: its alpha test off" row bounds what any one-draw form
could save. A depth pass through an entry of its own that computes the texture's alpha alone (A
without the colour arithmetic) is the next step where the form's row shows A's cost.

## The scene's own fragments by lean entries

`port/render/rd_vu_lean.c` (`rd_vu_lean.h`). At Enhanced on a phone with dual-source blending the
native draw takes list 0's world draws and draws their passes through `vu_np_ps` (the reference's
passes take it too at a fractional scale). `vu_np_ps` is one program for every DrawCB a VU draw
gives it: the GS levels' and the nearest filter's paths, TEXA, DATE, the clip plane, every alpha
test and every blend form are branches on DrawCB words at each pixel, and its discards keep every
pass's depth test after shading, the one-pass draws' too (the discard-free twins and the fast
build exist only for `vu_ps_nodual`, [PIPELINES.md](PIPELINES.md#the-discard-free-twins)).

**What a list 0 fragment does** (`vu_common.hlsli` `vu_pixel`, the integers of "the pixel side's
integers"): the colour rounded (`floor(c + 0.5)`); S/Q and T/Q (one divide); one texture fetch
by the sampler at the interpolated coordinate (`Sample`: the Enhanced filter's trilinear or
anisotropic over the port's mips; no GS-level or GS-grid path at Enhanced for these draws, those
are the Original preset's and the TIM2's own levels', `gs_sample`); the texel to its byte; TEXA
(none: an RGBA32 texel is returned as it is; a CLUT texture is decoded to RGBA8 once on the CPU,
`rd_tex.c`, so no dependent read); MODULATE (`(t c) >> 7`); the alpha test; the dual-source outputs
(`c0` the colour over 255, `c1` the As factor over 128). The fog is not in it (the fog's own pass).
The colour clamp is the modulate's `min(., 255)`. Nothing of it is a per-draw constant that could
move to the vertices exactly: the divide and the floors are per pixel by the GS's arithmetic.

**The census** (committed fixtures, 82 frames, 8,549 mesh, skinned and grid draws of list 0, read
from the commands offline): every one textured, MODULATE with TCC, an RGBA32 texel, both filters
linear, no GS levels, no TEXA per texel, no DATE; 99.2 % under ATST GREATER (AREF 0x60 with AFAIL
FB_ONLY, 0.8 % AREF 1 with RGB_ONLY), 14.2 % blended LERP As, 8.0 % with FBA. The fixtures' meshes
are generated strips, so their area is not the game's; on the real dumps the alpha plan takes 91 %
of the draws to one pass without the test (the depth-first split's section above).

**The entries**: one module a state combination, each compiled alone with the other forms' code
absent (a second form riding in one module as a run-time arm made the softening's lean entry 6 to
7 ms slower on the phone with the arm off). Each holds the set's words as constants (textured,
MODULATE with TCC, RGBA32, no GS levels, nearest, DATE, clip plane, Full pixel crop, PABE, FIX
factor or premultiplied form) and FBA off or on (the `_fba` entries), by the alpha test's form:
`vu_np_lean_nd_ps` no test and no discard at all, with early fragment tests declared; `vu_np_lean_s_ps`
no test, the side band's discard kept; `vu_np_lean_a_ps` GREATER, the passing fragments kept (the
split's first pass, or AFAIL KEEP); `vu_np_lean_b_ps` GREATER, the failing ones kept (its second).
Each has its `_nodual` twin. AREF, the fused kick's mark (an interpolated input) and the two-pass
blend's words stay run-time reads. SPIR-V (DXC with the build's flags; words, instructions,
blocks, conditional branches, OpKill): `vu_np_ps` 5695, 1145, 201, 75, 4; nd 732, 59, 5, 1, 0;
s 1508, 163, 17, 6, 1; a and b 1534, 171, 19, 7, 2; the `_fba` forms 57 to 61 words more, the
`_nodual` twins 52 to 74 more (`vu_np_ps_nodual` 5760).

**Why the bytes are the same**: a pass takes an entry (`rd_vl_eligible`) only when its DrawCB holds
exactly that entry's constants, so every value the entry reads is the DrawCB's own and it runs
`vu_np_ps`'s statements on `vu_np_ps`'s values. The nd entry in addition needs the side band's flag 0
at every pixel: a native draw of an exact command (every corner at its GS position with w 1, so a
clipper adds no corner whose flag is not a number; the native vertex shaders output the flag 0 at
every corner); every other pass without the test takes the s entry. With no discard and no depth
output a pixel's depth test early or late changes no byte; the declaration lets the GPU test and
write the depth before shading the pass's hidden pixels. `rd_vu_lean_test` holds the CPU's checked
bits to the shader's own `VU_LEAN_FIXED_MASK` line.

**The self-test** (`rd_vuprepass_selftest.c`, after the native draw's check and the depth-first
split's, with the native draw's verdict given): SCENE at its size cleared; the world's state with an
8 x 8 RGBA32 texture whose alphas lie in 0..128; prelit code 34 meshes, one a case: no test, the
split, LERP As, FBA, the split with FBA, DECAL (must be refused); then an untextured quad at GS Z 0
with the Z write off (a depth one arm wrote and the other did not shows in the colour). Drawn by the
native draw where it is on, then with it held (the reference's passes); each arm after its
pipelines are made draws the frame three times, without the entries, with them, without again: the
two without must give the same bytes (else "not tested", no verdict on the entries) and the one
with must give theirs, two passes through the entries at least, DECAL and the probe refused; a
failure names the case whose cell holds the first differing texel. An entry that drew nothing is
not used in play (an nd pass then takes the s entry). Its modules are made there and its pipelines
released after it. `ICO_RD_VU_LEAN=sabotage` lets DECAL through the CPU's rule, so it must refuse.

**Isolation from the other start-up checks**: held, nothing of it exists on the device before its
own self-test (no module, no pipeline), and `rd__vl_pass` turns no pass while any other start-up
check draws (an attempt's self-test, the VU pre-pass's, the native draw's own word), whatever this
unit's state. The self-test's line ends with `vu lean: N passes through the entries during the other
start-up checks (the native draw's among them)`, 0; `rd_vu_lean_order` holds the native draw's
verdict to the same words with the unit asked as without it, at the phone's scale and at 1x, and
catches the mutant `ICO_RD_VU_LEAN=leak` (its entries taken during those checks). On the Pixel 4 XL
the native draw's check failed with the unit asked (held) and passed with it not asked; the unit
asked then made its eight modules at the renderer's start, before that check. Now it makes them at
its own self-test, and in a release candidate (or under `ICO_RD_VU_LEAN_TWOWAY=1`) the native draw's
check is drawn twice before its own run, without and with the modules made, its verdict not given,
the modules released after: `vu lean: two-way: the native draw's start-up check drawn before its own
run with this unit held, the same words both ways | without its modules made: passed: ... | with its
eight modules made: ...`.

**In play** its pipelines are made in the background between pictures (the twins' queue): a pass
whose lean pipeline is not made yet draws through `vu_np_ps`. On by default behind the self-test
(exact); off for a start after a lost one (`ICO_LOSS_ROW`); a pipeline the background could not make
turns it off for the run. The 10 s line: `window: vu lean: passes a picture through the lean
entries over R replays: nd N, nd_fba N, s N, s_fba N, a N, a_fba N, b N, b_fba N | kept on vu_np_ps
or moved (passes): texture t, ...`; `rd_replay_tool --stats`: `stats: vu lean: ...`. The rc bench's
rows (exact, the picture check): "list 0's no-planes passes by vu_np_ps (not the lean entries
vu_np_lean_ps and vu_np_lean_nd_ps)" (every pass by `vu_np_ps`: the entries' worth) and "list 0's
one-pass native draws by vu_np_lean_ps (not the discard-free vu_np_lean_nd_ps: their depth tested
after shading)" (the nd passes by the s entries: early depth's worth alone). `ICO_RD_VU_LEAN=0|1|held|sabotage`
(the tests' word, no setting).

**The two-pass roles** (a device without dual-source blending, and the rc bench's rows without it).
Under the two-pass blend every pass of list 0 drew through `vu_np_ps_nodual`, whose output reads the
pass's role from its DrawCB at each pixel (`DF_NODUAL_FACTOR`: the colour pass, also the one-pass
blend's carry; `DF_NODUAL_ALPHA_PASS`: the alpha pass; neither: a single pass), and the lean
entries' `_nodual` twins read the same words. Now the role is a constant too, one module a role
(`ICO_VU_LEAN_ROLE`, `vu_common.hlsli` `vu_lean_role_out`, straight-line, the fused kick's factor
1.0 a select): `vu_np_lean_<form>[_fba]_ps_nodual` the single pass, `vu_np_lean_<form>_col_ps_nodual`
the colour pass and the carry (FBA is never read there, so one a form; the carry's arithmetic is
the colour pass's, only the pipeline's alpha factor differs), `vu_np_lean_<form>[_fba]_alp_ps_nodual`
the alpha pass, its RGB not computed and taken only under a mask without R, G or B (`rd_vl_eligible`;
a role word that does not fit the mask, both words, or C1_DST keeps `vu_np_ps_nodual`, "two-pass
role"). The key's entry slot selects the module; no role word is read at run time. SPIR-V (words,
conditional branches): nd 376/0, nd_col 465/0, nd_alp 388/0; s 1200/5, s_col 1253/5, s_alp 1212/5;
a and b 1378/6, their col 1426/6, alp 1385/6 (the twins they replace: nd 784/4, s 1560/9, a and b
1586/10; `vu_np_ps_nodual` 5760/78). The dual-source entries and `vu_np_ps_nodual` are byte for byte
the modules before. On a device without the feature the twenty modules are made (not the eight)
and the self-test's replays (which draw two passes there, or the one-pass blend's carry where it is
on) test them; the unit's start asks for `vu_np_ps` made in either build there (`rd__vu_np_made`:
until this release it asked for the dual-source build, which such a device never makes, so the
unit was "off (no dual-source blending: ...)" on it and none of this ran). On a device with it none is made
in play; in a release candidate (or under the tests' `ICO_RD_VU_LEAN_NODUAL=1`) the self-test, once
its own verdict is on, draws its frame again with the two-pass blend set as the bench's rows set it,
the twenty against `vu_np_ps_nodual` byte for byte: `vu lean: two-pass arm (the bench's rows without
dual-source blending alone; the dual-source entries as their own arms decided): passed: the same
bytes, N passes; passes ...`. Its verdict decides the two-pass entries for the rows alone; a pass
of the rows whose two-pass module is not made or not tested keeps `vu_np_ps_nodual` ("its two-pass
entry not made": before this, such a pass would have taken the dual-source module under a
two-pass blend state), and a two-pass pipeline the background could not make turns those entries
off for the run, never the dual-source ones. The 10 s line and `--stats` add `, two-pass roles:
col_nd N, ..., alp_b_fba N` where one drew.

## The premultiplied VU draws by lean entries

`port/render/rd_vu_pm.c` (`rd_vu_pm.h`), the lean entries' build in `port/shaders/common.hlsli`
(`ICO_VU_LEAN_PM`, `ICO_VU_LEAN_LOD`, and `ICO_VU_LEAN_FBA` for the FBA entries).

**What lists 4-6 draw on the frames where they cost most.** The bench's floor rows put lists 4-6
("floor A with list 3" against "floor A with lists 3-6") at +2.6 to +6.6 ms on most kept frames
and at +28.2 (the title's lamps), +25.4 (the boat's effects, stage 42) and +14.5 (the deja vu
scene, stage 40) on the Pixel 4 XL. Their dumps' lists 4-6 hold the fog and its offset sprite
(each one full-target draw by a straight-line entry already) and 28, 36 and 39 mesh draws on SCENE
(the lamps' frame 4 particle draws more):
the lamps' light volumes and the effects' sheets and glows, textured, MODULATE with TCC, blended
by the GS's additive and subtractive modes (Cs FIX + Cd, Cd - Cs FIX, Cs As + Cd), ATE GREATER
AFAIL FB_ONLY with the Z write off (the alpha plan's one draw without the test), 25 of the lamps'
28 meshes on a texture with the GS's own levels (TEX1 MMIN 5, MXL 2). The lean entries of list 0
(above) refuse every one: "blend" (`DF_PREMUL`, `DF_FIX_FACTOR`) and "levels" (`DF_GS_LOD`), so
each such pass draws through `vu_np_ps` (5,695 SPIR-V words, 201 blocks, 75 conditional branches;
the 10 s line's "kept on vu_np_ps or moved" names thousands of both over the title's replays). The
bench's probe rows put one full-target draw through a minimal entry at 0 to 1.4 ms and the same
draw through `fx_frame_ps` at about +51: the module, not the pass or the pixel count, is the cost.
Which of these passes the lamps' frames spend the step on is not measured: the row below prices
them.

**The form.** Sixteen entries, `vu_np_pm[fix][_lod]_<form>_ps` for the forms `nd`, `s`, `a` and
`b` (the lean entries' alpha-test forms): the lean entries' build with the premultiplied words held
too (`ICO_VU_LEAN_PM` 1: `DF_PREMUL`, the factor As; 2: with `DF_FIX_FACTOR`, the factor FIX) and
the GS levels' (`ICO_VU_LEAN_LOD` 1: `DF_GS_LOD`, the level from TEX1's fields, the nearest filter
and the GS's grid held clear), FBA off. FIX and TEX1's fields stay DrawCB reads, as `vu_np_ps`
reads them. `vu_np_pmfix_s_ps` is 1,583 words, 17 blocks, 6 conditional branches;
`vu_np_pmfix_nd_ps` 807, 5, 1; `vu_np_pmfix_lod_s_ps` 1,948, 34, 12 (the level's MMIN and LCM arms
on DrawCB words). Without dual-source blending an add or a subtract is one pass already (the
two-pass blend splits only the lerps and Cd*FIX + Cs): its key carries the two-pass bit and its
DrawCB no pass word, and `vu_np_ps_nodual` draws it under the same fixed-function blend. Each entry
has a `_nodual` build (`ICO_NO_DUAL`: `vu_dual_out_f`'s premultiplied output, the dual-source
build's c0 without its unread c1; `vu_np_pmfix_s_ps_nodual` 1,345 words against the dual build's
1,565, the same 6 conditional branches), made on such a device alone and drawn in the same one
pass under the same blend state, no destination read; the self-test there compares them with
`vu_np_ps_nodual`. The start line says so: `vu pm: ... (..., one module a state; no dual-source
blending: their _nodual builds against vu_np_ps_nodual, one pass each as today's, no destination
read): on (self-test passed: ...)`. On a device with the feature a two-pass key (the forced
two-pass blend, the bench's rows) keeps `vu_np_ps_nodual` ("two-pass"), as a key with a pass word
does everywhere.

**The planes kept.** A pass of the reference's (not the native draw's) on a texture with GS levels
keeps the attribute planes at a fractional scale too (`rd_pixel_plan.c`: the level by Q), so it
draws through `vu_ps` (6,223 words, 209 blocks, 77 conditional branches), which no entry above
takes. On the phone's captured frames (a build-host script: each mesh's batches through VU memory
16..19, the region proof's box test) two of the lamps' code 32 meshes on the GS levels fail the
region proof (about 0.4 targets of GS pixels between them) and one on lamps-volume. Six more
entries, `vu_pm[fix]_lod_<s|a|b>_ps`, are `vu_ps`'s lean build with the same words held (the same
defines without `ICO_VU_NO_PLANES`); no `nd` form (a reference pass is never an exact native draw).
`vu_pmfix_lod_s_ps` is 2,353 words, 38 blocks, 13 conditional branches. A `vu_ps` pass without GS
levels (at a whole scale every reference pass keeps its planes) has none: "planes without GS
levels". The self-test's reference arm draws all six (its cells 4 to 7 and the bands are on `vu_ps`
there).

**FBA.** The boat scene's sea (stage 42, list 2: five prelit meshes, `st24aop_umi1` and
`st24aop_umi2`, over most of the picture) is Cs As + Cd with FBA on, no GS levels, ATE GREATER
AFAIL FB_ONLY with the Z write on (the split's two passes). The entries above hold FBA clear, so
its passes were kept on `vu_np_ps` ("blend or FBA"): the four `vu_np_ps` draws left in the boat
frames replayed at the Pixel 4 XL's setting (about 0.5 targets of pixels; matched to the sea by
their merged index counts, not by a per-draw trace), and 1,018 to 1,505 kept passes in each 10 s
block of stage 42 on the phone (3.5 to 5.3 a picture). They are not the lean entries' "levels"
refusals: in those blocks the "levels" count equals the `pm[fix]_lod` entries' passes a picture
(6.06 against 6.1, 1.76 against 1.8, 4.67 against 4.7, 2.0 against 2.0), and the frames' list 0
has no texture with GS levels and no nearest filter. Four more entries, `vu_np_pm_fba_<form>_ps`
(the As factor's build with `ICO_VU_LEAN_FBA` 1, no levels), take them: `vu_dual_out_f`'s FBA
statement (the alpha's MSB set on the integer) is the only change from the `pm` entries. `nd` is
828 SPIR-V words, `s` 1,604, `a` and `b` 1,626, none with a loop (`vu_np_ps` 5,695). FBA with the
FIX factor, the GS levels or the planes kept is not drawn by the committed frames and keeps
`vu_np_ps` ("blend or FBA"); the early twins have no FBA form. The self-test draws them in cells 12
and 13 (the split; Cd - Cs As without the test) and a band at code 36 (the `s` form through the
native draw), FBA on for those three alone.

**The same bytes.** A pass takes an entry (`rd_vpm_eligible`) only when its DrawCB holds exactly the
entry's constants, so every value the entry reads is the DrawCB's own and it runs `vu_np_ps`'s
statements on them, the arms it never takes absent. The two gates never take the same pass (the
lean entries refuse `DF_PREMUL`, this one takes nothing without it: `rd_vu_pm` checks both over the
forms). The start-up self-test (`vu pm`, after the lean entries' check) draws a frame of nine cells
on SCENE (both factors, add and subtract, the alpha plan's one draw and the split, a texture with
two GS levels under MMIN 5, a DECAL cell the CPU must refuse), two bands at code 36 across the
program's clip window on the levels (FIX add and As add, the alpha plan's one draw) and the depth
probe, by the native draw and by the reference's passes, each without the entries, with them and
without again, and compares every texel; sabotage lets DECAL through. The bands are the only
drawing of the lod entries' `s` form: a texture with GS levels keeps the attribute planes on the
reference's passes, so `vu_np_ps` draws it only through the native draw, where a pass without the
test takes `nd` unless its command is not exact (code 36 across the clip window, drawn once within
the gate). Without them `vu_np_pm_lod_s_ps` and `vu_np_pmfix_lod_s_ps` drew nothing at the start
and were not used in play: the phone's 10 s lines read "584 its entry not tested" on the lamps frame and
"1111" on lamps-volume (the lamps' "fogs" mesh, code 36, about four targets of GS pixels). The
verdict names any entry that drew nothing (`not drawn (not used in play): ...`), else `every entry
drawn`.

**Where.** `rd_replay_vu.c` asks it after the lean entries for each VU pass still on `vu_np_ps`. On
in a release and a release candidate (`RD_VU_PM_DEFAULT`) behind its self-test; off for a start
after a lost one and without dual-source blending (no two-pass build of the entries); off for the run where a pipeline of it cannot be made. `ICO_RD_VU_PM=0|1|held|
sabotage` is the tests' switch ([TESTING.md](TESTING.md)). Lines: `rd: vu pm: the additive and
subtractive VU passes (vu_np_ps's premultiplied forms) by lean entries (...): held until its
start-up self-test passes (...)`, then `...: on (self-test passed: the same bytes on WxH texels in
2 arms, ...)` or `...: off for the run (self-test ...)`; once an entry `rd: vu pm: a pass of a VU
draw drawn by vu_np_pmfix_s_ps, frame F (reported once an entry)`; 10 s `window: vu pm: P of N
pictures drew additive or subtractive VU passes through the lean entries, X passes a picture
(vu_np_pmfix_s_ps X, ...) | kept on vu_np_ps (passes): K two-pass, ...`; `--stats` `stats: vu pm:
... | N premultiplied passes through the lean entries (...) | kept on vu_np_ps: ...`. The rc
bench's row `the additive and subtractive VU passes by vu_np_ps and vu_ps (not their lean entries
vu_np_pm*_ps, vu_pm*_lod_*_ps)` (exact, the picture check), offered on a frame with such a draw on
SCENE, prices the entries against `vu_np_ps` and `vu_ps` on the same frame (the FBA entries' passes
too). Its second row, `the additive and subtractive VU passes with FBA (the boat scene's sea) by
vu_np_ps (not their lean entries vu_np_pm_fba_*_ps)` (exact, in the scene family), offered on a
frame with such a draw on SCENE where an FBA entry passed the self-test, prices those four alone.
Tests: `rd_vu_pm`, `rd_vu_pm_ab`,
`rd_vu_pm_selftest`, `rd_vu_pm_sabotage`.

**Not made yet.** Its pipelines, and the lean entries', are made by the twins' background queue
(`rd_pipeline.c`), batches of eight on the workers at low priority. The phone's first 10 s block on the
title read "986 not made yet" here and "not made yet 7559" in the lean entries' line: the queue
took a batch every other picture (a step to take the finished batch, the next to begin another),
so the title's keys waited for some tens of pictures. Now the step that takes a finished batch
begins the next one (still never waited for in play), and the queue runs for this unit alone too
(it ran only while the discard-free twins, the fast build, the one-pass blend or the lean entries
were on: with those off this unit's keys were never made). Both 10 s lines say how long it lasted:
`... | a pass not made yet in P pictures, the last replay R`.

**Lists 0-2 on the title and the rooms.** The same script over the captured title and room frames
finds every VU draw of lists 0-2 on SCENE in the lean entries' set (textured, MODULATE with TCC,
an RGBA32 texel, both filters linear, no GS levels, no DATE, no PABE or FIX factor), most under
ATE GREATER with the Z write on (the split's two passes, the `a` and `b` entries), but these: a
premultiplied add in list 2 (this unit's `a` and `b`), and in the rooms and the boat's effects
list 2's flares, Cs As + Cd with FBA (`st13b_flare`, 6 to 8 draws, 0.02 to 0.17 targets of GS
pixels), which both units refuse ("blend", "blend or FBA"). The lean line's other words on the
bench's frames come from elsewhere: "levels" and most of "blend" are lists 4-6's passes (above),
which reach this unit after the lean gate; "texture" is the bench's floor rows that draw list 0
untextured. So lists 0-2's cost on these frames is the lean entries' own passes, two a split
draw, over the pixels they cover (on the lamps frame list 0 about 2.5 targets of GS pixels and list
2 about 6.4).

## The premultiplied passes' depth test before their pixels

`port/render/rd_vu_early.c` (`rd_vu_early.h`), the entries' attribute in
`port/shaders/vu_prelit.hlsl` (`VU_PS_ATTR`, `ICO_VU_EARLY`).

**What lists 4-6 shade now.** With the premultiplied entries above in force the floor staircase
still puts lists 4-6 at +14.4 ms on the title's lamps, +17.1 on the boat's effects and +9.6 on the
deja vu scene (the step's rows on the Pixel 4 XL), and the probe rows put one full-target draw
through a minimal entry at 0 to 1.4 ms: what is left is the texels shaded times the entry's cost.
A build-host model of the captured frames at the GS's resolution (each list 4-6 mesh projected
through its program's matrix, VU memory 16..19; the depth of lists 0-2's mesh draws with the Z
write rasterised with their alpha test, skinned and grid draws left out, so the passing counts are
an upper bound; the colour by the texture, the vertex colour and the factor) gives, in targets of
the GS's 816x448:

| frame | covered | passing the depth test | changing the colour | where most of the failing texels are |
| --- | --- | --- | --- | --- |
| lamps | 10.9 | 3.3 | 2.3 | the "fogs" mesh (code 36 across the screen: 4.0 covered, 0.9 passing) and three clouds with vertices behind the eye (2.9, 0.03) |
| effects | 10.4 | 6.5 | 2.8 | three clouds behind the eye (3.0, none passing) |
| deja | 5.6 | 3.6 | 2.1 | four rain sheets and three clouds (2.6, 0.6) |

(the lamps' four particle draws are not modelled). Those passes are the `s` form: no exact
command, so the side band's discard stays in the entry. Qualcomm's guide for Adreno ("Adreno GPU
on Mobile: Best Practices", Early Z rejection) says early Z rejection is disabled where a shader
uses discard, and that the GPU rejects occluded pixels at up to four times its fill rate where it
is not: every texel of those passes is shaded before the depth test throws most of it away. The
`nd` form (no discard) declares early fragment tests already. Mesa's turnip driver (the open
driver for this GPU) tests the depth early for a discarding shader when the pass writes no depth
or stencil; what the phone's own driver does is not public: the bench row prices it.

**The form.** Eighteen entries, the premultiplied entries' `s`, `a` and `b` forms built again with
`ICO_VU_EARLY` (`[earlydepthstencil]`, the SPIR-V `EarlyFragmentTests` mode; nothing else in the
module changes, the pinned compiler's output compared): `vu_early_pm[fix][_lod]_<form>_ps` for
`vu_np_ps`'s twelve and `vu_early_planes_pm[fix]_lod_<form>_ps` for `vu_ps`'s six. A pass the
premultiplied entries took (`rd_vu_pm.c` asks this unit after its own turn) takes the twin of its
entry when its key writes no depth (the Z write off) and no stencil (no stencil mode): the alpha
plan's one draw without the test (every list 4-6 pass of the three frames) and a split's second
pass. A pass with the Z write on keeps its entry ("Z write"): the test before the shader would
write the depth of a fragment the shader then discards.

**The same bytes.** With nothing written to depth or stencil, the tests read the same buffer
before the shader as after it and decide the same; a fragment they fail writes nothing either way,
one they pass is shaded by the same statements on the same inputs and its discard drops it in both.
No query reads these passes' samples. The start-up self-test (`vu early`, the last check, after
the premultiplied entries' own) draws on SCENE at its size an occluder over the left part of six
bands (code 36 across the program's clip window, so no exact command: As add, FIX add, both on the
GS levels, a FIX subtract and an As subtract split with the Z write on), then a depth probe at GS
Z 0 over them that is drawn only where no pass wrote depth; as play draws them and, where the
native draw is drawing, again with it held (the reference's passes, `vu_ps`'s entries on the
levels); each without the twins, with them, without again; every texel compared, the splits' first
passes refused for their Z write. Sabotage: the rule does not look at the Z write, so a split's
first pass takes its twin too, the depth of every fragment its alpha test discards is written
before the discard, the probe is not drawn there, and the check refuses. A twin that drew nothing
in it is not used in play.

**Where.** `rd_vu_pm.c` `rd__vpm_pass`, after it turned a pass. On in a release candidate
(`RD_VU_EARLY_DEFAULT`) behind its self-test, where the premultiplied entries are on; off in a
release, for a start after a lost one, without dual-source blending, and for the run where a
pipeline of it cannot be made (the twins' background queue makes them; a pass whose twin is not
made keeps its entry). `ICO_RD_VU_EARLY=0|1|held|sabotage` is the tests' switch
([TESTING.md](TESTING.md)). Lines: `rd: vu early: the premultiplied VU passes with a discard (...)
by early twins (...) where the pass writes no depth and no stencil: held until its start-up
self-test passes (...)`, then `...: on (self-test passed: the same bytes on WxH texels in N arms,
...)` or `...: off for the run (self-test ...)`; once a twin `rd: vu early: a premultiplied pass
with a discard drawn by vu_early_pmfix_s_ps (...), frame F (reported once a twin)`; 10 s `window:
vu early: P of N pictures drew premultiplied passes with a discard by their early twins (the depth
test before the pixel), X passes a picture (vu_early_pmfix_s_ps X, ...) | kept on the
premultiplied entries (passes): K Z write, ...`; `--stats` `stats: vu early: ... | N premultiplied
passes through the early twins (...) | kept on the premultiplied entries: ...`. The rc bench's row
`the early twins vu_early_*_ps off: the VU passes with a discard that write no depth by their lean entries, the depth test after the pixel (list 2's splits, lists 4-6)` (exact, the picture check), offered on a frame
with such a draw on SCENE where both self-tests passed, measures what the early test is worth on
the same frame. Tests: `rd_vu_early`, `rd_vu_early_ab`, `rd_vu_early_selftest`,
`rd_vu_early_sabotage`.

**The lean entries' twins (lists 0-2).** On the title's frames the world's cost is texels that
fail the depth test and are shaded anyway (a build-host rasterisation of lists 0-2 over the
phone's captured frames at the GS's size, in the game's order, against SCENE's depth): list 2's
46 to 47 blended alpha-test splits cover 5.41 targets of which 2.24 pass the depth test on the
lamps' frame, 3.53 of 1.38 on the dark title, 2.24 of 1.49 on lamps-volume. Every one is LERP As
with the Z write on under AFAIL FB_ONLY (the dumps), and both its passes draw through a lean
entry with a discard (`vu_np_lean_a_ps`, `vu_np_lean_b_ps`: the phone's 10 s line on the title, "a
29.5, b 29.5" passes a picture). Six more twins, `vu_early_lean_<s|a|b>[_fba]_ps` (the lean entries'
own defines with `ICO_VU_EARLY`; each its entry's SPIR-V word for word but one `OpExecutionMode
EarlyFragmentTests`, checked by `rd_vu_early` in the embedded table), taken by the same rule from
`rd_vu_lean.c` `rd__vl_pass` after it turned a pass. By `rd_pipeline.c`'s split: pass a (split 1,
or AFAIL KEEP's one pass) has the draw's Z write; pass b none under FB_ONLY and RGB_ONLY, the
draw's under ZB_ONLY (its colour masked); FB_ONLY with the Z write off is one draw without the test
(the `s` or `nd` form). So the title's list 2 splits keep the late test in pass a and take
`vu_early_lean_b_ps` in pass b; RGB_ONLY with the Z write off takes both; ZB_ONLY keeps both late.
The `nd` entries declare early tests already. A two-pass key (no dual-source blending, or the
bench's rows without it) keeps its `_nodual` entry ("two-pass"). Lists 0-2 bind no stencil; the
stencil modes (the shadow count, DATE's bit, the shadow tiles' bit) are refused. The replay tool's
hidden-draw measurement (`rd_occlusion.c`) is refused while armed ("the occlusion measurement": its
queries would count a fragment the test before the pixel passes and the shader discards); the skin
check's queries draw keys these never turn; no query counts shader invocations. The check draws
six more bands, above the premultiplied ones and under the same occluder and probe: no test with
and without FBA (`s`, `s_fba`), LERP As under FB_ONLY with the Z write and FBA off and on (the
title's form: `a` refused, `b`), under RGB_ONLY with the Z write off (`a` and `b`, with FBA the
`_fba` pair); the lean entries turn passes during it as the premultiplied ones do. Where nothing
reached the twins or no pass with the Z write met the rule it says "not run", never "failed". The
10 s line and `--stats` count the passes kept on their entries by reason, the `nd` forms among them
("no discard (early already)"). The rc bench's row is offered also on a frame with a textured VU
pass on SCENE that writes no depth while the lean entries are on: `the early twins vu_early_*_ps off: the VU passes with a discard that write no depth by their lean entries, the depth test after the pixel (list 2's splits, lists 4-6)`. Whether the Adreno's driver
tests these passes early already is not known (Mesa's turnip keeps a discarding shader without
depth or stencil writes at `A6XX_EARLY_Z`, `tu_cmd_buffer.cc` `tu6_build_depth_plane_z_mode`;
Qualcomm's guide says a discard turns early Z off); the row says. The fragment entry ids: 197
slots of 256 with these six.

**What the model says is left.** On the three frames the texels that change the destination's
colour are 2.1 to 2.8 targets of GS pixels, a small part of the 5.6 to 10.9 covered. Of the
covered texels that pass the depth test, two kinds change nothing the CPU cannot know: a pass
whose factor makes every texel's term 0 (Cd - Cs FIX with FIX 0, one full-target sheet on deja;
two of the effects' sheets at FIX 2, whose texture and vertex colour keep `floor(Cs FIX / 128)` at
0, 1.5 targets), and the parts of a light volume's texture whose texels are black (the effects'
sheets: a box of the texture's live texels, widened by the bilinear footprint, keeps 4.5 of the
7.3 targets their passes cover). Neither is drawn away here: every one of those texels still
writes the destination's alpha (As, the mask has A), so leaving them out is exact only where that
alpha is written again before anything reads it (on the lamps' title the glow's first sprite of
list 7, on the boat and deja the motion blur's sprite, by the frames' commands; the composites'
alpha passes rest on the same proof, `rd_alpha_drop.c`). On the lamps' title the textures' GS levels spread their live texels to the
edges, so the box keeps everything.

## Lists 4-6's zero work not drawn

`port/render/rd_zero_cut.c` (`rd_zero_cut.h`), the store plan's scan (`rd_store_plan.c`, after the
composites' alpha drop) and the VU draw (`rd_replay_vu.c` `doVuDraw` and its particle draw).

Why. With the motion blur and the softening off the lists 4-6 step of the floor staircase on the
Pixel 4 XL is +14.8 ms on stage 45's slowest picture, +12.5 and +15.0 on stage 42's two, +9.5 on
stage 40's, while the early twins' row (above) reads about 0 on every one of them: the texels that
fail the depth test are not the cost, the texels drawn are. A build-host model of those frames at
the GS's 816x448 (every list 4-6 MESH and PARTICLES draw rasterised against the depth of lists
0-2's meshes; in targets of 816x448) gives stage 45's step as two particle commands of 50 sprites
each (Cs As + Cd, grey 128, alpha 1 to 9, the 64 x 64 corner of a 256 x 256 puff): 9.6 targets
covered, 9.2 passing the depth test, 1.2 changing the colour. 14 of the 100 sprites add nothing
anywhere, the others only near their centre. Stage 40's has 39 meshes at FIX 0 (Cs FIX + Cd: zero
added at every texel), 1.9 targets covered and 0.8 passing besides two whole-target sheets behind
the scene. Every one of these draws writes As into SCENE's alpha, and on every frame of the set
that alpha is written whole again before any command reads it (the aura's paste in list 8,
cleanUpFB's first sprite in list 7), by the rule of the composites' alpha drop
(`rd_alpha_drop.c` `rd_adrop_effect`).

What. Where that rule holds for a list 4-6 VU command on SCENE (the scan opens it at the command
and closes it at the first command after that writes SCENE's alpha whole, or refuses at a read of
that alpha or its top bit, the fog, a pass window, the upscaler's read or the replay's end) and
its state adds a term (ABE with Cs FIX + Cd, Cd - Cs FIX, Cs As + Cd or Cd - Cs As; no PABE, no
DATE, the Z write off):

- a mesh at FIX 0 under a FIX form is not drawn;
- a particle command on a plain RGBA32 image (MODULATE, no GS levels, no pack replacement, no
  alpha coverage boost) has each sprite's term bounded by the 2 x 2 bilinear footprints' maxima
  over the texels its ST rectangle reaches, one footprint more on each side, at its grey and
  alpha (`rd_zc_live`: min((Cs F) >> 7, 255) with Cs and F the footprint's largest); a sprite with
  no live footprint is not drawn, the others are drawn in at most four runs of consecutive sprites
  (vertex ranges of the same draw), each under the scissor of its sprites' live boxes (the live
  footprints mapped onto the sprite's screen rectangle, two GS pixels more on each side) inside
  the draw's own scissor. The runs are chosen by a least-cost split over the sprites in order
  (the texels of the sprites' rectangles inside their run's box, a run costing 1/256 of the
  window). A sprite that may read the texture's generated levels (more than half a texel a target
  pixel) keeps its whole rectangle and is dead only where no texel of the image can add.

Exact: a texel left out adds 0 to R, G and B and its alpha is overwritten before any read; the
drawn sprites keep their vertices and interpolation, only the scissor bounds them. It adds no
pass, pipeline, instance or vertex; a particle command it cuts is drawn as up to four draws (one
where its live sprites are one run). Default: on in a release candidate behind its start-up check
(`RD_CHECK_ZERO_CUT`, the table's last: a FIX 0 band mesh, 24 sprites of a puff with alphas 0 to
23 and a grey 0 every seventh, cleanUpFB's alpha sprite after them; without, with and without
the unit, every texel compared; "not run" where nothing reached it), off in a release and after
a lost start. `ICO_RD_ZERO_CUT=0|1|held|sabotage` (the sabotage shrinks every live box by twelve
GS pixels: live texels cut, the check must refuse).

Lines: `rd: zero cut: lists 4-6's additive and subtractive VU work that adds nothing to SCENE's
colour (...) not drawn where SCENE's alpha is written again before any read: on (self-test passed:
the same bytes on 3040x1440 texels, N drawn, 1 mesh not drawn, S sprites not drawn, B cut to their
live boxes, in T ms, its K pipelines released)`; 10 s `window: zero cut: P pictures left out lists
4-6's zero work: M meshes at FIX 0 and C particle commands not drawn, S sprites not drawn, X
particle commands cut into R runs under their live boxes' scissors | drawn whole (commands): no
overwrite before the replay's end 3, ...`; `--stats` `stats: zero cut: ...`. The rc bench's row
`lists 4-6's zero work drawn: FIX 0 meshes, particle sprites and texels that add nothing, drawn
whole (not left out where SCENE's alpha is dead)` (exact, the picture check) is offered where the
self-test passed and the frame has such a command on SCENE; it measures what leaving that work out
is worth. Tests: `rd_zero_cut`, `rd_zero_cut_ab`, `rd_zero_cut_selftest`, `rd_zero_cut_sabotage`.

## The crack fill's snapshot on the bench

`port/render/rd_crack_fill.c`. On the Pixel 4 XL the fill takes no copy of SCENE: its snapshot is
taken by the swap (FILLSWAP, its self-test passed in the phone's log: "SCENE's colour swapped with its
snapshot texture where the fill takes its snapshot, the fill drawn over every texel ...: no copy of
the picture, no load"), so the fill's draw writes every texel of SCENE, a texel that is no crack
its own snapshot texel. The "pass and copy" share of its cost ("the crack fill's taps off" row) is
that full-target draw and its pass, not a copy, and there is no copy to share with the motion blur's
swap or the DATE snapshot. A fill restricted to tiles with a crack candidate cannot take the swap
(every texel must be written after it), so it needs the copy and the loaded pass back, the traffic
the swap removed; it is not built. The rc bench prices the swap itself, exact (its self-test holds
the two forms' bytes): "the crack fill's snapshot by a copy of SCENE, its pass loaded (not the
swap)" where the swap is on, "the crack fill's snapshot by the swap: ..." where it is off.

## Straight-line entries

`port/render/rd_fx_straight.c` (`rd_fx_straight.h`), `port/shaders/fx_straight.hlsl`.

**The rule they follow.** On the Pixel 4 XL the forms that won were larger but lost their loops and
branches: the glow's WORK2 into WORK0 at fixed taps (`fx_box9x13_ps`, no loop, 117 constant-offset
loads) against `fx_plain_ps` (two loops, 42 branches), and the softening's SCENE into AA0 by
per-scale unrolled entries. Loops and data-dependent branches in a full-target pixel shader are
what cost on that GPU; straight-line code with constant-offset loads is cheap even when long.

**The census.** Every pixel entry that draws a full target or more than a quarter of one on the
phone's frames (SCENE there is 3042 x 1440, 4.38 Mpx), compiled by hand with the pinned DXC and the
build's SPIR-V flags, counted from the SPIR-V: words, instructions, blocks, loops (each by what its
exit condition depends on), conditional branches (each by what its condition depends on: U a
per-draw word of the DrawCB or FrameCB, so a pipeline key could hold it; P the fragment's position;
D a value loaded from a texture; - a constant DXC left), discards, fetches (how many at a constant
offset), and fetches whose coordinate depends on a loaded value. The dependence is a data-flow scan
of the module (stores to a local array merged), so a D can be a table the draw reads at a per-draw
address.

| entry, its draw on the phone | words | insts | blocks | loops | cond. branches | discards | fetches (const. offset) | coord. from a load |
|---|---|---|---|---|---|---|---|---|
| `fx_mblur_gather_ps`, the motion blur (1 x SCENE) | 6,740 | 1,597 | 241 | 0 | 87 (U 75, P 11, D 1) | 1 | 9 (2) | 0 |
| `fx_mblur_ps` | 5,425 | 1,278 | 185 | 0 | 66 (U 61, P 4, D 1) | 1 | 6 (0) | 0 |
| `fx_mblur_direct_ps` | 6,822 | 1,616 | 248 | 0 | 90 (U 78, P 11, D 1) | 1 | 10 (0) | 0 |
| `fx_blend_ps`, the aura's paste drawn whole (1 x SCENE) | 8,446 | 2,056 | 352 | 2 (P) | 125 (U 109, P 6, D 2, - 8) | 2 | 7 (0) | 0 |
| `sprite_reduce_ps`, the reduction and the softening's composites (1 to 3 x SCENE) | 3,639 | 869 | 128 | 1 (U) | 49 (U 35, P 9, D 2, - 3) | 1 | 4 (0) | 0 |
| `soft_fold_ps`, the reduction with the softening folded (1 x DISPLAY) | 3,135 | 724 | 81 | 1 (U) | 27 (U 22, P 2, - 3) | 0 | 3 (0) | 0 |
| `sprite_comp_ps`, the shadow composites (3 x SCENE, empty tiles skipped) | 1,014 | 246 | 31 | 0 | 11 (U 10, D 1) | 1 | 1 (0) | 0 |
| `sprite_comp_date_ps` | 1,198 | 291 | 37 | 0 | 13 (U 11, D 2) | 2 | 2 (0) | 0 |
| `crack_fill_ps`, the crack fill (1 x SCENE) | 7,505 | 1,780 | 318 | 0 | 154 (U 25, P 67, D 62) | 1 | 29 (0) | 5 |
| `crack_fill1_ps` | 2,713 | 641 | 105 | 0 | 49 (U 5, P 27, D 16, - 1) | 1 | 11 (0) | 0 |
| `fog_crack_ps`, the fog after the fill | 9,717 | 2,288 | 386 | 0 | 175 (U 52, P 63, D 60) | 2 | 28 (0) | 7 |
| `fog_lut_ps`, the fog (1 x SCENE) | 3,248 | 760 | 100 | 0 | 36 (U 32, D 4) | 2 | 3 (0) | 2 |
| `fog_lut_buffer_ps` | 3,317 | 777 | 103 | 0 | 37 (U 33, D 4) | 2 | 3 (0) | 2 |
| `fx_paste_ps`, the glow's paste (1 x SCENE) | 3,430 | 765 | 72 | 0 | 26 (U 22, P 4) | 1 | 5 (0) | 0 |
| `fx_mask_ps`, the glow's mask (1 x WORK2, SCENE's size) | 7,501 | 1,780 | 276 | 0 | 99 (U 94, P 4, D 1) | 2 | 10 (0) | 0 |
| `fx_const_ps`, cleanUpFB and the aura's paste over rows proven alpha 0 (2 to 3 x SCENE) | 1,003 | 225 | 13 | 0 | 6 (U 2, P 4) | 1 | 0 | 0 |
| `fx_box9x13_ps`, the glow's WORK2 into WORK0 (0.05 Mpx) | 9,935 | 2,011 | 81 | 0 | 31 (U 24, P 4, D 1, - 2) | 2 | 117 (117) | 0 |
| `fx_glowblur_ps`, the glow's blur (20 passes of 0.05 Mpx) | 2,179 | 470 | 27 | 0 | 9 (U 9) | 0 | 18 (0) | 7 (its taps from a per-draw table) |
| `fx_aura_rows_ps`, the aura's SCENE into ROWBOX (FEED128's width x SCENE's rows, 0.3 Mpx) | 2,732 | 649 | 85 | 1 (P) | 30 (U 23, P 3, - 4) | 1 | 1 (0) | 0 |
| `fx_aura_sum_ps` (FEED128, 0.03 Mpx) | 4,365 | 1,067 | 176 | 1 (P) | 65 (U 53, P 5, D 3, - 4) | 3 | 2 (0) | 0 |
| `blit_ps`, the present (1 x the window) | 923 | 215 | 23 | 0 | 8 (U 8) and a switch | 0 | 1 (0) | 0 |
| `blit_scene_ps`, the present from SCENE | 1,670 | 370 | 30 | 1 (U) | 10 (U 7, - 3) | 0 | 2 (0) | 0 |
| `blit_fold_ps`, the present fold (1 x the window; [RENDER_POST.md](RENDER_POST.md#the-present-fold)) | 1,736 | 388 | 33 | 1 (not scanned) | 11 (not scanned) | 0 | 2 (0) | not scanned |
| `blit_tone_ps` | 1,120 | 250 | 23 | 0 | 8 (U 8) and a switch | 0 | 1 (0) | 0 |
| `sprite_flat_ps`, the untextured sprite (the fog's offset, the pause dim: 1 x SCENE each) | 1,172 | 285 | 41 | 0 | 15 (U 13, P 2) | 1 | 0 | 0 |
| `sprite_a1x_fixed_240x206_ps`, the softening's SCENE into AA0 (SOFTREG's, for reference) | 6,592 | 1,318 | 50 | 0 | 18 (U 16, D 2) | 1 | 72 (72) | 0 |
| **`fx_straight_aura_ps`** (built here) | 2,042 | 419 | 1 | 0 | 0 | 0 | 5 (4) | 0 |
| **`fx_straight_mblur_ps`** (built here) | 2,145 | 438 | 1 | 0 | 0 | 0 | 5 (4) | 0 |
| **`crack_straight_22_ps`** (the crack fill at a reach of 2 x 2) | 1,818 | 358 | 5 | 0 | 1 (D: the early leave) | 0 | 15 (13) | 1 (the end's colour) |
| **`crack_straight_32_ps`** (the crack fill at a reach of 3 x 2) | 2,092 | 409 | 5 | 0 | 1 (D: the early leave) | 0 | 19 (17) | 1 (the end's colour) |
| **`fog_straight_ps`** (the fog's one case) | 1,740 | 358 | 3 | 0 | 1 (D: the Z test's discard) | 1 | 3 (0) | 2 (the table) |
| **`sprite_straight_tex_ps`** (for `sprite_reduce_ps`, `sprite_comp_ps`: the reduction, the levels) | 470 | 99 | 1 | 0 | 0 | 0 | 1 (0) | 0 |
| **`sprite_straight_tex_fix_ps`** (for `sprite_reduce_ps`: the softening's composites) | 630 | 132 | 1 | 0 | 0 | 0 | 1 (0) | 0 |
| **`sprite_straight_date_gt_ps`** (for `sprite_comp_date_ps`: the shadow composites) | 772 | 164 | 3 | 0 | 1 (D, the discard) | 1 | 2 (0) | 0 |
| **`sprite_straight_flat_ps`** (for `sprite_flat_ps`: LERP As, unblended) | 241 | 53 | 1 | 0 | 0 | 0 | 0 | 0 |
| **`sprite_straight_flat_fix_ps`** (for `sprite_flat_ps`: LERP FIX) | 401 | 86 | 1 | 0 | 0 | 0 | 0 | 0 |
| **`sprite_straight_tex_fades_ps`** (for `sprite_reduce_ps`, 3,639 words and one loop: the reduction with the fades fold) | 2,738 | 449 | 3 | 0 | 1 (P: the bars' row split) | 0 | 3 (0) | 0 |
| **`soft_fold_one_ps`**, **`soft_fold_two_ps`** (for `soft_fold_ps`) | 1,054; 1,359 | 218; 279 | 1 | 0 | 0 | 0 | 2; 3 (0) | 0 |
| **`blit_copy_ps`**, **`blit_copy_tone_ps`** (for `blit_ps`, `blit_tone_ps`: the present) | 257; 586 | 58; 120 | 1 | 0 | 0 | 0 | 1 (0) | 0 |
| **`fx_paste_straight_ps`** (the glow's paste) | 1,738 | 360 | 1 | 0 | 0 | 0 | 4 (4) | 0 |
| **`fx_mask_straight_ps`** (the glow's mask) | 1,697 | 358 | 3 | 0 | 1 (D: the alpha test's discard) | 1 | 4 (4) | 0 |
| **`fx_const_straight_ps`** (the constant fold) | 317 | 69 | 1 | 0 | 0 | 0 | 0 | 0 |

**What was built.** The two full-target blended sprites with the most control flow, each for the one
DrawCB form the phone draws, as an entry of its own (one basic block, no loop, no branch, no
discard; the GS bilinear's four taps as four loads at constant offsets from one base texel, the
snapshot's one load):
- `fx_straight_mblur_ps` (`ICO_FX_MBLUR=1 ICO_FX_STRAIGHT=2`), the motion blur: TEXTURED, MODULATE,
  TCC, LINEAR, ABE, DST (flags 0x1099), TEXA word 0x100 (RGB24 under mode 0), ALPHA 0x64 (LERP
  FIX), COLCLAMP on: the phone log's "flags 0x1099, TEXA word 0x100, FIX 36".
- `fx_straight_aura_ps` (`ICO_FX_BLEND=1 ICO_FX_STRAIGHT=1`), the aura's paste drawn whole: the same
  flags (FEED128 is a work buffer, so the GS's own bilinear, no above-1x kernel), an RGBA32 texel,
  no alpha test, ALPHA 0x44 (LERP As), COLCLAMP on: the phone log's "flags 0x1099, alpha 128, ALPHA
  register 0x44".
CLAMP_S, CLAMP_T, PABE and FBA may be either way: inside, the addressing is the identity under
both, and PABE and FBA are arithmetic in the entry. The per-draw branches go to the pipeline key
(one entry a case, the CPU's gate the exact words), the position branches (the coverage test, the
"taps inside" test and the general path behind it) go to the CPU: `rd__fx_straight_inside` finds
the destination texels covered by the sprite whose taps all lie inside the source and its TEX0
size, from the DrawCB and the FrameCB the replay binds (seen made by `rd__frame_group_ex`), each
float step taken over its reach with a margin; the entry draws them under a scissor and the entry
that took the sprite (`fx_blend_ps`; `fx_mblur_gather_ps`, `fx_mblur_direct_ps` or `fx_mblur_ps`)
draws the rest under scissors in the same pass, as `rd_fx_box.c` splits the glow's reduction. At
the phone's sizes the inside is 3042 x 1438 of SCENE's 3042 x 1440 for both (a C mirror of the
entry's float steps in `rd_fx_straight_test`). The divide of the texel's position by the target's
scale is made unconditionally (the gate admits only a target above 1x on both axes, where the
general entry divides too); `fx_src_crop16`'s test is left out (round(0) is 0). The entries compute
the replaced entries' integers in their order, so the bytes are the same. A start-up self-test
makes the modules (nothing of them is on the device before it) and draws each sprite three times into
one random destination (the replaced entry whole, the split, the replaced entry whole again: a
reference that does not give its own bytes twice is no verdict) at 3.75 x 3.214 and 2x, three DrawCB
forms each; the inside must hold texels. Default on (exact); off for a start after a lost one;
`ICO_RD_FX_STRAIGHT=0|1|sabotage` the tests' switch.

Lines: `rd: fx straight: the aura's paste drawn whole and the motion blur by straight-line entries
(...): aura on (the build's default; self-test passed: ...); motion blur on (...)`, `rd: fx straight:
self-test of fx_straight_mblur_ps against fx_mblur_ps whole: passed: 296904 texels the same, 294054
of them by fx_straight_mblur_ps, at 3.75x3.214 and 2x, three forms each`,
`rd: fx straight: the motion blur drawn by fx_straight_mblur_ps over 3042x1438 at 0,1 of 3042x1440
(4374396 texels; 2 rects beside it by fx_mblur_gather_ps, 6084 texels), frame F (...; reported
once)`, a kept sprite's reason once a reason; the 10 s line `window: fx straight: the motion blur: N
of M with its inside by fx_straight_mblur_ps (I texels, R beside it by its own entry), K kept whole
(reasons)`; `--stats`: `stats: fx straight mblur on (self-test ...): T of S split, I texels by
fx_straight_mblur_ps, R beside it`, a line an entry. The rc bench's rows (exact, the picture check):
"the motion blur by its own entry alone (not its straight-line entry fx_straight_mblur_ps over its
inside)" and "the aura's paste drawn whole by fx_blend_ps alone (not its straight-line entry
fx_straight_aura_ps over its inside)": each turns off its own entry alone, so its delta is that
entry's worth against the entry the phone draws today. With the straight entry on, the motion
blur's gathers row prices the gathers over the edge strips only (the inside is the straight entry's).

**The screen sprites, the fold and the present, one entry a case** (`port/render/rd_sprite_straight.c`,
`rd_sprite_straight.h`; `port/shaders/sprite_straight.hlsl`, `blit_straight.hlsl`). The lean sprite
entries that draw over the whole picture still choose every arm by a DrawCB word at every texel:
`sprite_reduce_ps` (the reduction above 1x and the softening's composites), `sprite_comp_ps` and
`sprite_comp_date_ps` (the shadow levels and composites), `sprite_flat_ps` (the fog's offset, the
pause dim), `soft_fold_ps` (the reduction with the softening folded), and
`blit_ps` / `blit_tone_ps` (the present). Which per-draw cases occur was read from the committed
real-frame fixtures, not from the log (no line prints these DrawCBs): every list of every fixture
walked with the state in force at each draw (`tools/fixture_draw_states.py --summary` over the
commands' state deltas: TEST, ALPHA, ABE, FBA, PABE, COLCLAMP, TEXA, TEX1, CLAMP, TEXTURE) gives
one combination of the words those entries read a draw kind:

| draw kind (fixtures' draws) | the words in force | the case |
|---|---|---|
| the reduction's textured sprite (81) | MODULATE, TCC, bilinear, no alpha test, no blend, FBA 0, PABE 0, an RGBA32 texel | `TEX`: `sprite_straight_tex_ps` |
| the shadow levels (234) | the same (ALPHA FIX 0x80 with ABE off) | `TEX` |
| the softening's composites (6, five fixtures; two in `fx-deja`) | the same under LERP FIX (the level 24, 38, 39 or 64: a per-draw value read as data) | `TEX_FIX`: `sprite_straight_tex_fix_ps` |
| the shadow composites (234) | MODULATE, TCC, DATE with DATM 0, ATST GREATER AREF 0 AFAIL KEEP, LERP As | `DATE_GT`: `sprite_straight_date_gt_ps` (the phone, no local read: DATE by the snapshot) |
| the untextured full-frame sprites (lists 4 and 11) | LERP As (modes 4 and 7), LERP FIX, or no blend; no alpha test, FBA 0, PABE 0 | `FLAT`, `FLAT_FIX` |
| the softening in the reduction | one composite or two, each MODULATE with TCC and no FBA, the fixed-function rounding (64), the reduction's MODULATE with TCC, no fades fold | `soft_fold_one_ps`, `soft_fold_two_ps` |
| the same with the fades fold (the Pixel 4 XL's play: not in the fixtures, below) | the same with DF_FOLD and one to four steps | `soft_fold_one_fades_ps`, `soft_fold_two_fades_ps` |
| the reduction with the fades fold, the softening off (below) | `TEX`'s words with DF_FOLD and one to four steps | `TEX_FADES`: `sprite_straight_tex_fades_ps` |
| the present | `rd_present.c` blit's one DrawCB: the tint 0x80 on every channel, MODULATE, TCC, RGBA32 | `blit_copy_ps`, `blit_copy_tone_ps` |

Without dual-source blending each LERP is two passes (or the one-pass blend's colour pass): the
colour pass carries the factor in c0.a, the alpha pass c0 alone, so the cases' `_nodual` twins are
the plain output (`TEX`, `DATE_GT`, `FLAT`: one pass and every alpha pass) and the factor outputs
(`TEX_FIX`, `FLAT_FIX` with FIX; `sprite_straight_date_gt_asf_ps_nodual` and
`sprite_straight_flat_asf_ps_nodual` with As). Each entry is the lean entry's statements for its
case with the run-time flags as constants: no loop (the fades fold's count is never in a case), no
branch on a DrawCB word, no position branch (those were the fold's bars and DF_NEAREST's rounding:
never in a case, so no draw is split into an inside and edges); the one data branch kept is the
shadow composites' discard, DATE and the alpha test as one integer test (it skips the fragment's
write, colour, alpha and depth alike, which no select can). The alpha test's reference is read as
data (the case is the compare). The gate (`rd__sstr_case`, pure) takes a DrawCB only when every flag
`sprite_ps` reads is the case's (DECAL, FBA, PABE, the premultiplied and Cd x FIX forms, nearest,
the GS's levels, above 1x, the fades fold, DATM, the planes, AA1 all clear) and the pass bits fit
the key's build; the general lean entry keeps every other draw.

Where: `rd_pixel_plan.c` notes each screen draw's case with its key and command (`rd__sstr_note`,
the DrawCB final there); `rd_pipeline.c rd__set_pipeline` turns a bind the lean entries turned
(`rd_comp_spec.c`, `rd_reduce_hw.c`, `rd_soft_hw.c`, `rd_flat_hw.c`) to the case's entry when every
note of the run's commands names the same case (`rd__sstr_turn`: the same key, the run's
commands); `rd_soft_fold.c` and `rd_present.c` ask `rd__sstr_fold_pipe` and `rd__sstr_blit_pipe`
with the DrawCB they draw. Each pipeline is the general key's with the fragment entry alone changed
(the fold's on the three-texture layout), so every fixed-function state is the same; the twins join
the start-up set once their self-test passed (`rd__sstr_keys`). Three start-up self-tests (one
check, `RD_CHECK_SPRITE_STRAIGHT`, after the lean entries', the fold's and the `fx straight` checks;
the modules made there, lesson 8) draw the references (`sprite_ps`, `soft_fold_ps`, `blit_ps` and
`blit_tone_ps`), the entries, the references again into one random destination at 3040 x 1440 (an
816 x 448 GS frame) and 2x, and compare every byte: ten sprite bands (the reduction's tint and
corners apart, LERP FIX 24 and 100, the shadow composite at AREF 0 and 60 over a random DATE
snapshot, the untextured LERP As, As 7, FIX 48 and unblended; on a device without dual-source
blending each through the two-pass blend's passes), four fold bands (one composite at FIX 24 and
128, two at 39 then 38 and 64 then 100), six present bands (linear, nearest mirrored, linear with a
crop, each with and without the colour adjustment). Every entry of the build must be drawn. Default
on (exact); off for a start after a lost one (`ICO_LOSS_ROW`); `ICO_RD_SPRITE_STRAIGHT=0|1|sabotage`
the tests' switch (sabotage: the straight arm's first band with another vertex colour, FIX or
source rect).

Lines: `rd: sprite straight: the reduction, the shadow levels and composites, the softening's
composites, the untextured sprites, the softening in the reduction and the present by straight-line
entries, one a per-draw case (no loop, no branch on a DrawCB word): reduce on (the build's default);
softcomp on; shadow on; flat on; fold off, its self-test not run; present on; reducefades on` (the
line names the reduction with the fades fold too), `rd: sprite straight: self-test of the sprite entries against sprite_ps: passed: 5295104
texels the same, 5 entries, at 3040x1440 and 2x` (and of the fold entries against soft_fold_ps, of
the present entries against blit_ps and blit_tone_ps), `rd: sprite straight: the shadow composites
by sprite_straight_date_gt_ps, frame F (sprite_straight_date_gt_ps; reported once)`, a kept reason
once a group; the 10 s line `window: sprite straight: reduce: T of S, K kept (...); softcomp: ...;
N lean draws of no built case kept their lean entry`; `--stats` a line a group: `stats: sprite
straight shadow on (self-test passed: ...): T of S turned`. Counts illustrative. The rc bench's
rows (exact, the picture check), a group each, drawn the other way round so each delta is the
group's entries' worth against the lean entries the phone draws today: "the reduction and the
shadow levels by their lean entries alone (not their straight-line entry sprite_straight_tex_ps)",
"the softening's composites by sprite_reduce_ps alone (not their straight-line entry
sprite_straight_tex_fix_ps)", "the shadow composites by sprite_comp_date_ps alone (not their
straight-line entry sprite_straight_date_gt_ps)", "untextured sprites (the fog's offset, the pause
dim) by sprite_flat_ps alone (not their straight-line entries sprite_straight_flat_ps)", "the
softening in the reduction by soft_fold_ps alone (not its straight-line entries soft_fold_one_ps,
soft_fold_two_ps and their fades forms)", "the present by blit_ps alone (not its straight-line entry blit_copy_ps)". What
each saves on the phone is not measured yet.

**The fold with the fades fold.** The Pixel 4 XL's play does not draw the fold's built cases: the
release candidate's 10 s lines at stage 3 read `sprite straight: ... fold: 0 of 257, 257 kept (257
its DrawCB not one of the built cases)` beside `pixel diet per replay: ... fades fold 2.0`: the
reduction there carries the fades fold (DF_FOLD), which the two cases above refuse, so every play
picture's fold is `soft_fold_ps` with its loop over the steps (81 blocks, 27 branches). (That DF_FOLD
is the word refused is inferred from those two lines and the gate, not logged.)
`soft_fold_one_fades_ps` and `soft_fold_two_fades_ps` (`BS_ENTRY` 5 and 6) are the two cases with
the fades fold on: its at most four steps written out in `soft_fold_ps`'s order, each step's
arithmetic as there (`gs_fold_ch`, the step's alpha), taken where `gs_fold_applies` holds (the step
below the count, a bars-only step on a bar's row) by a select over bits, no short-circuit operator
(HLSL 2021's `&&` and `||` branch): one SPIR-V block, no branch (2,147 and 2,452 words). The gate:
DF_FOLD with `aux1.x & 7` from 1 to 4 (a step past the third reads `aux0.w`, as the loop does), the
rest the plain cases' words; DF_FOLD with no step is the plain case. The same bytes (each step the
reference's statement under the same condition, in the same order). The fold's self-test draws two
bands more: one composite with two steps (the second bars-only, the fixed-function rounding of the
steps) and two composites with four (the second and fourth bars-only, the GS's floor), the bars a
few rows inside each band. On in every build with the softening in the reduction
(`RD_SSTR_FADES_DEFAULT`, or `ICO_RD_SPRITE_STRAIGHT=1`; without them the fold's draw is kept on
`soft_fold_ps`, counted as not a built case); the fold group's bench row switches them with the
other two.

**The reduction with the fades fold.** With the softening off (the Pixel 4 XL's setting) the
reduction above 1x of a picture whose list 11 ended in full-picture fade sprites (the fades fold,
`rd_fades_fold.c`) is a DrawCB `TEX` refuses: DF_FOLD with one to four steps. The phone's sixteen
slow-scene frames drew it in fourteen, 2.15 M texels each, through `sprite_reduce_ps` (3,639 words,
the fold's loop). `sprite_straight_tex_fades_ps` (`SS_IN` 4, with its `_nodual` twin) is `TEX` with
`sprite_fold`'s statements written out: the rows of the bilinear's two taps, the split where they
lie on either side of a bar's edge under a bars-only step (each row sampled alone at its centre),
each of the four steps on each row taken by a select where `gs_fold_applies` holds (bits, no
short-circuit operator), the two rows weighed as the filter weighs them, else the sampled texel's
row alone. The one branch is the row split's (`[branch]`: only the rows at a bar's edge take it),
no loop (2,738 words). The gate (`rd__sstr_case`): `TEX`'s words with DF_FOLD and `aux1.x & 7` from
1 to 4, no alpha test, an RGBA32 texel, the output As or c0 alone (dual-source, or the two-pass
blend's alpha pass); refused, and drawn by `sprite_reduce_ps` as before: no step or five to seven,
the FIX or the colour pass's As output, every other flag the plain cases refuse, the alpha test,
another texel format. Its own start-up self-test (`self-test of the reduction with the fades fold
entries against sprite_ps`: two bands, two steps with the second bars-only under the fixed-function
rounding and four with the second and fourth bars-only under the GS's floor, the bars' rows a few
rows inside each band so the split runs), so a failure there leaves the other sprite cases on; its
own group (`reducefades`) and bench row: "the reduction with the fades fold by sprite_reduce_ps
(not its straight-line entry)" where the entry is on, "the reduction with the fades fold by its
straight-line entry sprite_straight_tex_fades_ps (not sprite_reduce_ps)" where it is off; offered
where the frame has a reduction, the fades fold is on and the softening is not in the reduction.
The host A/B (`rd_sprite_straight_ab`) holds `fx-vu-3086` for it at Enhanced 2x.

**The reduction's own run.** A straight-line entry turns a lean entry's bind where a note of the
draw's case matches it (`rd__sstr_turn`), and the match is `rd__soft_hw_run_holds`: the note's
command from the run's opener up to, not including, the command being replayed (`ord < cur`). The
`<` is needed: `doScreen` fills the next run's DrawCB (its note at `cur`) before it flushes the run
before it, so at that flush the note at `cur` is the next run's. The reduction above 1x never met
the test: `doBlurSpriteDraw` (`rd_replay.c`) records the reduction's sprite and flushes its run in
the same command, so its own note is at `cur` and the reduction stayed on `sprite_reduce_ps` (or
`sprite_comp_ps`) in play, while the straight-line entries drew only runs flushed by a later
command. `rd__sstr_own_holds` adds the one case where a note at `cur` is the bind's own: the run's
opener is the command being replayed (the owner `cur + 1`), inside the reduction's window
(`rd_reduce_hw.c` `rd__reduce_hw_begin` / `_end`: the run before is flushed first, the reduction's
sprite is alone in its run, and no later run's note exists yet). Every other draw keeps `ord <
cur`. The entry's own conditions are unchanged (its case `TEX` or `TEX_FADES`, its group on, its
self-test passed, its pipeline made); the bind it turns is the reduction's own entry's (turn 2), so
`ICO_RD_REDUCE_HW=0` leaves it on `sprite_ps` as before. The same bytes (the entries are held to the
lean entry by their self-tests). On in every build; `ICO_RD_SSTR_OWN_RUN=0|1|sabotage` is the tests'
switch (sabotage: the own run's draw by `sprite_straight_flat_ps`, so the bytes must differ).
Lines: once, `rd: sprite straight: the reduction's sprite, its run flushed by its own command, drawn
by sprite_straight_tex_fades_ps in place of its lean entry, frame F (its own run; reported once)`;
`--stats` adds to the `reduce` and `reducefades` lines `; the reduction's own run on: N turned`
(those draws are in the group's turned and seen counts too). The rc bench's row (effects, exact,
the draws it changes counted as replaced): "the reduction's sprite by its lean entry (its own run
not turned to its straight-line entry)" where it is on, "the reduction's sprite by its straight-line
entry through its own run (not its lean entry)" where it is off; offered where the frame has a
reduction, the reduction's own entry is on and the sprite or the fades self-test passed. Host A/B:
`rd_sstr_own_run_ab` and `rd_sstr_own_run_sabotage` (`lists/reduce_hw.txt` at the Pixel 4 XL's
setting).

**Left as it is, and why.**
- The cases the fixtures do not hold (DECAL, FBA, nearest, an alpha test on the levels): the lean
  entries draw them as before.
- `crack_fill_ps`: built since, below ("The crack fill's inside"): its early leave kept as the one
  branch, the rest straight.
- `fog_lut_ps`: built since, below ("The fog by one entry for its one case"): one case occurs.
- `fx_paste_ps`, `fx_mask_ps`, `fx_const_ps`: built since, below ("The glow's paste, its mask and
  the constant fold").
- `fx_glowblur_ps`, `fx_box9x13_ps`, `fx_aura_sum_ps`: small targets (0.03 to 0.05 Mpx a pass).

### The crack fill's inside

`port/render/rd_crack_straight.c` (`rd_crack_straight.h`), `port/shaders/crack_straight.hlsl`.

**What the phone runs.** The fill takes `crack_fill1_ps` only at a reach of at most 1 texel on both
axes (`rd_crack_fill.c` `fillPipes`); every scale the Pixel 4 XL runs is past that, so it draws the
general `crack_fill_ps` over SCENE every fogged picture: a reach of 2 x 2 in play (3.75 x 3.214,
"crack fill: N replays filled (scale 3.75x3.214; reach 2x2 texels; ... 257 of them by two
gathers)") and 3 x 2 on the frames 512 GS pixels wide, the logo and the title (5.938 x 2.512, the
log's one "crack fill: the general shader (crack_fill_ps) (scale 5.938x2.512, reach 3x2 texels)",
printed once when the shader changes). Its snapshot is taken by the swap there ("261 snapshots by
the swap, 0 copied"), so the mode is COPY with EARLY, KEEP_A after the glow's alpha, and GATHER at
2 x 2 only (the gathers need a reach of at most 2 on both axes). In that shader the early test
itself sits behind a branch on the mode, the reach and the position, and the search after it is
154 conditional branches.

**What was built.** One entry a reach the phone draws, `crack_straight_22_ps` and
`crack_straight_32_ps`: `crack_test.hlsli`'s `crack_at` with the reach a constant, its loops
unrolled, every depth read a load at a constant offset from the texel, every test a product of 0s
and 1s and every choice a select (`select()` under HLSL 2021, the `?:` of 2018 for the Direct3D 11
build). One branch is left: the early leave, decided by the texel's own depth and its nearest
neighbours (1 texel each way, 2 across at a reach of 3), which returns the texel's own snapshot
texel; the leave measured as a win (the "early leave off" row: +1.7 to +2.9 ms). The colour of the
end a crack takes is one load at a coordinate from the verdict. The gate: `crack_fill_ps`'s own key
(no depth attachment, one sample), the DrawCB's reach the entry's, the texel at its own column (not
a held fill's border block), the mode COPY with EARLY (KEEP_A read as a select, GATHER the same
verdict). The entry draws the texels R + 1 or more from every edge on each axis of reach R (where
every tap of `crack_at`, the run's ends and the texel beyond each, lies inside the depth and
`crack_depth` is the load itself) under a scissor; `crack_fill_ps` draws the rest under scissors in
the same pass (`rd_crack_fill.c` `fullscreenAt`, every fill's one draw). At SCENE 3042 x 1440 the
inside is 3036 x 1434 (2 x 2) and 3034 x 1434 (3 x 2).

**Exact.** A start-up check of its own (`RD_CHECK_CRACK_STRAIGHT`, run inside the crack fill swap's
check after the fill's own early-leave test) makes the two modules and draws one target in six
blocks (each entry's reach by three modes: the phone's COPY KEEP_A EARLY and GATHER where the fill
draws its gathers, COPY EARLY, COPY KEEP_A EARLY) over a depth of near blocks with holes and slits
and a farther surface (runs of every length to the reach and past it) three times: `crack_fill_ps`
whole, the split, `crack_fill_ps` again; every byte compared. `ICO_RD_CRACK_STRAIGHT=sabotage` draws
the split's inside with KEEP_A the other way, so the check must refuse. A C mirror of both forms
(`rd_crack_straight_test`) agrees on the verdict and the end at every inside texel of six random
depths (165,240 texels, 20,498 of them cracks). Default on; off for a start after a lost one.

**What is not built.** The two-level form (a first straight pass writing a crack mask, the fill
reading it): it adds a full-target pass, and lesson (2) priced one more end and begin of SCENE's
pass at 1.7 to 3.0 ms; no row prices it, so it stays a proposal. Reaches the phone does not draw
(1 x 1 has `crack_fill1_ps`; 3 x 3, 2 x 3) keep `crack_fill_ps`.

**Rows and lines.** The rc bench's "the crack fill by crack_fill_ps alone (not crack_straight_22_ps,
_32_ps over its inside)" draws every fill by `crack_fill_ps` whole, so its delta is the entries'
worth on the same frame (exact, the picture check). With the entries on, the fill's other rows
change meaning: "the crack fill's early leave off" takes EARLY out of the mode, which the gate
refuses, so that row now prices `crack_fill_ps` without its early leave against the straight
entries; "the crack fill's early test by its loads (not gathers)" changes only the edge strips.
Lines: `rd: crack straight: the crack fill's inside by straight-line entries (...) at a reach of 2x2
and 3x2, crack_fill_ps beside it: on (the build's default; self-test passed: 36864 texels the same,
33002 of them by the entries, reaches 2x2 and 3x2, three modes each)`, `rd: crack straight: the fill
drawn by crack_straight_22_ps over 3036x1434 at 3,3 of 3042x1440 (4353624 texels; 4 rects beside it
by crack_fill_ps, 26856 texels), frame F (mode 15; reported once)`, a kept reason once each; the 10 s
`window: crack straight: N of M fills with their inside by a straight-line entry (A by
crack_straight_22_ps, B by crack_straight_32_ps; I texels, R beside them by crack_fill_ps), K kept
whole (reasons)`; `--stats`: `stats: crack straight on (self-test ...): T of S split (22: A, 32: B),
I texels by the entries, R beside them by crack_fill_ps`. Counts illustrative.

### The fog by one entry for its one case

`port/render/rd_fog_straight.c` (`rd_fog_straight.h`), `port/shaders/fog_straight.hlsl`.

**The cases that occur.** Every fog command of the 82 committed fixtures (66 fogs, one in each of 66
fixtures) is drawn under the same state, read from the commands (the last `RDC_TEST`,
`RDC_TEXTURE`, `RDC_PABE`, `RDC_ALPHA` and `RDC_FBA` before each `RDC_POST_STUB` of `RD_POST_FOG`):
Z GEQUAL with no alpha test, MODULATE with TCC, PABE 0, ALPHA LERP As FIX 128, FBA 0, ZFog.c's own
words. On the phone the depth is D32F_S8 (PSMZ32 at 2^-33) and SCENE is above 1x, so the DrawCB
words `fog_lut_ps` branches on (32 of its 36 conditional branches) are the same at every fog.

**What was built.** `fog_straight_ps`: `fog_lut_ps`'s statements for that case, every choice the
gate fixes left out and the two it does not (FBA, Full pixel's crop of the depth's width) made
selects; `fog_gs_z`'s top band and `gs_z_to_depth` as selects (the band's difference taken at 0 or
above: the same value inside the band). One branch is left, the Z test's discard (a stored depth
nearer than the fog sprite's, 0xFFFFFF: data, so kept; it fires on texels of the float depth's top
band); the alpha test's discard is gone (no alpha test). The depth's load and the table's two loads
at the index from it stay (they are the fog). The gate: `fog_lut_ps`'s key (`RD_FS_FOG`, the
dual-source build, no destination read, one sample; the early fog's key with SCENE's depth bound
too), Z GEQUAL, a float depth's GS Z scale, no 24-bit steps, no read sabotage, above 1x, MODULATE
with TCC, no PABE, FIX or premultiplied factor, no alpha test. The draw is the fog's own (doFog):
the twin key's pipeline in place of `fog_lut_ps`'s, nothing else changed; no CPU split (the entry
has no position test). Without dual-source blending: `fog_straight_ps_nodual`, the same
statements with `gs_dual_out`'s two-pass output (c0 = RGB and the stored alpha over 255, its alpha
the factor As/128 where the DrawCB's `DF_NODUAL_FACTOR` is set, a select): it draws the fog's
colour pass and alpha pass where `fog_lut_ps_nodual` drew them, and the one-pass blend's carry
(the colour pass with the alpha by the blend constant: one pass) where that blend takes the fog's
pair, so it adds no pass. The gate takes `gs.nodual` 1 or 1 with the one-pass bit, and only where
that build is made (a device without the feature; its check then compares it with
`fog_lut_ps_nodual`); a forced two-pass blend on a device with the feature keeps
`fog_lut_ps_nodual`. Its start line says so: `fog straight: ... in place of fog_lut_ps (no
dual-source blending: fog_straight_ps_nodual in place of fog_lut_ps_nodual, ...; no destination
read): on (...; self-test passed: ...)`. On such a device the 10 s line's counts are passes (a fog
drawn in two passes counts two).

**Exact.** Its own start-up check (`RD_CHECK_FOG_STRAIGHT`, after the fog fill's) makes the module
and replays a frame of its own on SCENE at its real size and scale twice, `fog_lut_ps` then
`fog_straight_ps`: 8 x 2 cells of triangles at fog indices 9 to 241 with fractions (the table read
between two entries, dithered), one cell behind the sprite's Z (0xFFFF8000: the discard), the
clear's depth 0 between the columns; a band of SCENE's rows across the cells read back after each,
every byte compared; the second replay must draw the entry (a failure's words count its draws).
`ICO_RD_FOG_STRAIGHT=sabotage` draws its second replay with FBA the other way, so the check must
refuse. Where the depth path chosen before it (the fog's own check, the local probe) is the local
read or the buffer, the fog draws `fog_lut_local_ps` or `fog_lut_buffer_ps`, of which the entry has
no form (with dual-source blending or without): the check makes and draws nothing and says `not
run: the fog's depth path is local: its fog drawn by fog_lut_local_ps, of which fog_straight_ps has
no form` (or `buffer`), the state `off, nothing of it on the fog's depth path`. A device without
dual-source blending that has the local read (the tile class, Vulkan, not the subpass read) takes
that path since the fog's local read counts its `_nodual` build; without the local read (the Mali
class) its fog reads the depth in place or through its copy and `fog_straight_ps_nodual` draws it. A C mirror
(`rd_fog_straight_test`) holds the selects to `fog_lut_ps`'s Z and verdict over 2,000,000 depths
(the top band, past 0xFFFF0000 sprite Zs). Default on where the check passed; off for a start after
a lost one; in `rd_replay_tool` the check runs only under `ICO_RD_FOG_STRAIGHT`.

**Rows and lines.** The rc bench's "the fog by fog_lut_ps (not its own entry fog_straight_ps)" draws
every fog by `fog_lut_ps` (exact, the picture check): its delta is the entry's worth. Lines: `rd: fog
straight: the fog of a float depth above 1x by its own entry (...) in place of fog_lut_ps: on (the
build's default; self-test passed: 97344 texels of SCENE the same, 1 fog draws by fog_straight_ps)`,
`rd: fog straight: the fog drawn by fog_straight_ps, frame F (flags 0x..., Z scale 1.16415e-10;
reported once)`, a kept reason once each; the 10 s `window: fog straight: N of M fogs by
fog_straight_ps, K kept (reasons)`; `--stats`: `stats: fog straight on (self-test ...): T of S fogs by
fog_straight_ps`. Counts illustrative.

### The glow's paste, its mask and the constant fold

`port/render/rd_glow_straight.c` (`rd_glow_straight.h`), `port/shaders/glow_straight.hlsl`.

**The cases that occur.** Read from the 82 committed fixtures' commands (the state before each
staticBlur sprite: `RDC_TEXTURE`, `RDC_FILTER`, `RDC_WRAP`, `RDC_ALPHA`, `RDC_ABE`, `RDC_PABE`,
`RDC_FBA`, `RDC_TEST`, `RDC_TEXA` and the `RdPostRec`): the glow's paste (WORK3 over SCENE) is one
case in 47 of 47, MODULATE with TCC, LINEAR, CLAMP on both axes, ALPHA 0x68 (Cs FIX + Cd) FIX 128,
PABE 0, FBA 0, no alpha test; the glow's mask (SCENE's alpha into WORK2) one case in 47 of 47,
MODULATE with TCC, LINEAR, CLAMP on both axes, PABE 1, FBA 0, ATE with ATST LESS and AFAIL KEEP;
cleanUpFB's two untextured sprites over SCENE (94, the constant fold's) one form. Which of them a
frame draws is the light plan's: the dark plan draws none, the lamps' plan no mask.

**What was built.** One entry a case, each the spec entry's statements (`fx_paste_ps`,
`fx_mask_ps`, `fx_const_ps`) with every per-draw choice the gate fixes left out and the rest
arithmetic: FIX, FBA, AREF and the colour read as values; CLAMP and REPEAT the identity inside;
`fx_src_crop16`'s test left out (round(0) is 0). The GS bilinear's four taps as loads at constant
offsets from one base texel; the position tests (the coverage and the taps' edges) moved to the
CPU: the entry draws the texels the sprite covers with both taps of each axis inside the source and
its TEX0 size (`rd__fx_straight_inside`), the constant fold the covered texels
(`rd__glow_straight_cover`), each float step taken over its reach with a margin; the spec entry
draws the rest under scissors in the same pass (`rd_fx_plan.c` fxDraw, not on the local read).

| replaced | words | blocks | cond. branches | new entry | words | blocks | cond. branches | fetches (const.) |
|---|---|---|---|---|---|---|---|---|
| `fx_paste_ps` | 3,430 | 72 | 26 (U 22, P 4) | `fx_paste_straight_ps` | 1,738 | 1 | 0 | 4 (4) |
| `fx_mask_ps` | 7,501 | 276 | 99 (U 94, P 4, D 1) | `fx_mask_straight_ps` | 1,697 | 3 | 1 (D, the alpha test) | 4 (4) |
| `fx_const_ps` | 1,003 | 13 | 6 (U 2, P 4) | `fx_const_straight_ps` | 317 | 1 | 0 | 0 |

**Exact.** Its own start-up check (`RD_CHECK_GLOW_STRAIGHT`, after the straight-line entries' of
`rd_fx_straight.c` in the lamps' list, the spec entries' checks before it) makes the three modules
and per entry draws the sprite three times into one random destination (the spec entry whole, the
split, whole again) at 3.75 x 3.214, 2x and 3.75 x 3.214 under Full pixel's crop (9 texels a
side: the lists' passes' FrameCB with vpo.z and their exact viewport, the mask's source crop in
DrawCB scale.z, as the phone's cropped play draws them), three DrawCB forms each (FIX, FBA, AREF,
CLAMP and REPEAT varied), every byte compared; the inside must hold texels. `ICO_RD_GLOW_STRAIGHT=sabotage`
gives the split's first band another RGBAQ. Default on; off for a start after a lost one.

**Rows and lines.** The rc bench's "the glow's paste by fx_paste_ps alone (not fx_paste_straight_ps
inside)", "the glow's mask by fx_mask_ps alone (not fx_mask_straight_ps inside)" and "the constant
fold by fx_const_ps alone (not fx_const_straight_ps inside)": each turns off its own entry alone
(exact, the picture check). Lines: `rd: glow straight: the glow's paste, its mask and the constant
fold by straight-line entries (...) over their inside, their own entries beside them: paste on (...;
self-test passed: ...); mask on (...); const on (...)`, `rd: glow straight: self-test of
fx_paste_straight_ps against fx_paste_ps whole: passed: ...`, `rd: glow straight: the glow's paste
drawn by fx_paste_straight_ps over WxH at X,Y of 3042x1440 (...; N rects beside it by fx_paste_ps,
...), frame F (flags 0x...; reported once)`, a kept reason once each; the 10 s `window: glow
straight: the glow's paste: N of M with its inside by fx_paste_straight_ps (...), K kept whole
(...); ...`; `--stats`: `stats: glow straight paste on (self-test ...): T of S split, I texels by
fx_paste_straight_ps, R beside it`, a line an entry.

### The paste's and the motion blur's lean entries

`port/render/rd_post_lean.c` (`rd_post_lean.h`), `port/shaders/post_lean.hlsl`.

**List 7 on the opening's lamp and dark pictures.** The bench's floor rows put list 7 at +12.5 ms
(lamps), +11.7 (lamps with a volume) and +15.7 (dark) over the crack fill, 8 passes and 27 draws
more; every one of the three is a lamps-plan picture (the bench's "cuts: plan lamps"). Draw by
draw, from the frames' commands, the phone's once lines and the bench's rows (a lamps frame and a dark one):

| draw | target, pass | entry | texels | loads a texel | bench row (not drawn) |
|---|---|---|---|---|---|
| WORK2's fill | WORK2 3040x1440, SCENE's depth loaded and stored | the pass's clear (the lamps plan's (0, 0, 0, 0)) | - | - | about 0 |
| the lamps' meshes (6, 2, 2) | the same pass, Z GEQUAL against SCENE's depth, no Z write | a VU entry (no line names the lamps' own: `vu_np_ps` or a lean one) | not modelled | 1 sample | +4.1 lamps, +1.4 dark (slower: not explained) |
| the reduction | WORK0 408x128 | `fx_box9x13_ps` over 405x127, `fx_plain_ps` beside it | 51,435 | 117 | -4.5, -4.35 |
| the blur | WORK1 and WORK0 408x128 | `fx_glowblur_ps` (2,179 words, 27 blocks) | 2 x 52,224 | 7 filtered + 11 | about 0 |
| the eye blur, WORK0's clear | WORK3, WORK0 408x128 | small | 52,224 each | - | about 0 |
| the paste | SCENE, its own pass (loaded and stored) | `fx_paste_straight_ps` over 3042x1433, `fx_paste_ps` beside it | 4,359,186 | 4 (WORK3) | -3.1, -4.0 |
| cleanUpFB's two sprites | SCENE, the fog's pass | `fx_const_straight_ps` | 2 x 4,377,438 | 0 | -0.6, -1.2 |
| the motion blur | SCENE, its swap's pass (not loaded) | `fx_straight_mblur_ps` over 3038x1438, `fx_mblur_gather_ps` beside it | 4,368,644 | 5 (DISPLAY 4, the snapshot 1) | -3.6 (rooms -3.0 to -4.2) |

The rows add up: on lamps 4.5 + 3.1 + 3.6 + 0.6 = 11.8 of the step's 12.5 (13.2 an earlier build); the whole
glow (-11.2 lamps, -10.6 dark) less its parts leaves 3.0 and 1.1 for the lamps' pass (its meshes,
its 20.9 MB of SCENE's depth loaded and stored). The bench's adreno probes price one full-target draw with
one load in a pass of its own at 0.9 to 1.6 ms; the paste and the motion blur cost about 2 to 2.5
more each with fewer or as many loads, so what is left in them is their texel's arithmetic.

**What was built.** Every paste and every motion blur of the 82 committed fixtures, and the
phone's, draws with RGBAQ 128 128 128 128 (the pastes FIX 128, the motion blurs FIX 24, 32 or 36:
build-host's postcases.py), where MODULATE, the paste's premultiplied add, PABE and COLCLAMP are
the identity and the motion blur's alpha is 128 (TEXA's 0x80 times 128, its MSB set). Two
entries keep the straight-line entries' position statements and compute the GS bilinear and the
blend's lerp in floats: every value is an integer 0..255 or a sixteenth (a 128th) of one, so
a + floor((b - a) (f / 16)) is a + (((b - a) f) >> 4) exactly, for either sign.

| replaced | words | instructions | new entry | words | instructions | fetches |
|---|---|---|---|---|---|---|
| `fx_paste_straight_ps` | 1,738 | 360 | `fx_paste_lean_ps` | 1,470 | 308 | 4 |
| `fx_straight_mblur_ps` | 2,145 | 438 | `fx_mblur_lean_ps` | 1,735 | 358 | 5 |

Both one block, no branch. The gate (`rd__post_lean_why`): the straight-line entry's own, RGBAQ
128 128 128 128, the paste's FIX 128 with FBA off, the motion blur's FIX at most 128. The
straight-line units draw their split as before; `rd__post_lean_pick` swaps the inside's pipeline
only, so the texels drawn and the draws are the same.

**Exact.** `rd_post_lean_test` checks the float forms against the integers over every value
(a, b, f; Cs, Cd, FIX 0..128). Its own start-up check (`RD_CHECK_POST_LEAN`, after the pause
menu's in the lamps' list) makes the two modules and per entry draws the sprite three times into
one random destination (the spec entry whole, the split with the lean entry inside, the spec entry
whole again) at 3.75 x 3.214 and 2x, three DrawCB forms each, every byte compared.
`ICO_RD_POST_LEAN=sabotage` moves the inside's U one source texel. On in a release and a release
candidate behind that self-test; off for a start after a lost one.
whole again) at 3.75 x 3.214, 2x and 3.75 x 3.214 under Full pixel's crop (9 texels a side, the
lists' passes' FrameCB with vpo.z and their exact viewport), three DrawCB forms each, every byte
compared. `ICO_RD_POST_LEAN=sabotage` moves the inside's U one source texel. On in a release candidate,
off in a release; off for a start after a lost one.

**Rows and lines.** The rc bench's "the glow's paste's inside by fx_paste_straight_ps (not its
lean entry fx_paste_lean_ps)" and "the motion blur's inside by fx_straight_mblur_ps (not its lean
entry fx_mblur_lean_ps)": each draws its inside by the straight-line entry instead (exact, the
picture check). With the lean entries on, the straight-line rows ("... by fx_paste_ps alone (not
fx_paste_straight_ps inside)", "the motion blur by its own entry alone (not its straight-line
entry ...)") price the spec entry against the lean one. Lines: `rd: post lean: the glow's paste and
the motion blur with their straight-line entries' inside by lean entries (...): paste on (a release
candidate's default; self-test passed: ...); mblur on (...)`, `rd: post lean: self-test of
fx_paste_lean_ps against fx_paste_ps whole: passed: ...`, `rd: post lean: the glow's paste's inside
drawn by fx_paste_lean_ps in place of fx_paste_straight_ps (4359186 texels), frame F (flags 0x...,
RGBAQ 128 128 128 128, FIX 128; reported once)`, a kept reason once each; the 10 s `window: post
lean: the glow's paste: N of M insides by fx_paste_lean_ps (I texels), K kept by
fx_paste_straight_ps (...); the motion blur: ...`; `--stats`: `stats: post lean paste on
(self-test ...): T of S lean, I texels by fx_paste_lean_ps`, a line an entry.

**The last step.** After list 7 the floor adds +2.7 to +3.6 ms with lists 11 and 12: one more
SCENE pass (colour 16.7 MB loaded and stored, its depth 20.9 MB loaded and not stored) with list
11's draws, the same commands on every frame of the corpus: a whole-frame untextured sprite with
ALPHA (Cs - Cd) As + Cd at A 0 (the colour unchanged) and a Z write at ZTST ALWAYS, the fades
fold's whole-frame white at 7/128 with a Z write at ZTST ALWAYS, and the two cinematic bars where
they show. The two Z-writing sprites are kept on `sprite_ps` (the flat entry's key refuses a depth
write: `rd: flat: an untextured screen draw kept sprite_ps: not a key of the form (a depth test or
write ...)`). Nothing reads that depth after them (every later test ALWAYS, the store plan: "last
touch in the last pass", the pass stores no depth); left as an open item.

### The motion blur's axis table

`port/render/rd_mblur_axis.c` (`rd_mblur_axis.h`), `port/shaders/mblur_axis.hlsl`.

**What the draw costs.** On the bench's twelve fixed frames of the Pixel 4 XL the row "the motion blur's draw not drawn,
its swap kept" reads -2.9 to -4.8 ms (12 of 12 agreeing) and "the motion blur off: no swap, no
draw" -2.6 to -3.6: the swap is free, the draw is the cost. The adreno probes price one
full-target draw with one point load or one bilinear tap, blend on or off, at 0 to 1.4 ms in a pass
of its own. The rows that change the draw's fetches move it by less than the noise: three gathers
for four loads -1.5 to +1.0, the forms' entry without DISPLAY's four loads -1.2 to +1.0 against the
straight-line entry with them, one load for four in the forms' entry +0.1 to +2.7 (slower: a
larger module). The cost is the arithmetic of 4.37 M texels.

**What a texel computes (the phone's play, its log).** SCENE 3040x1440 at 3.75 x 3.214 for the
GS's 816 x 448, Full pixel's crop of 10 texels (`rd: display: scene 3.75x3.21429 (3040x1440) ...
frame 816 GS wide (exact 810.67: cropped)`); the motion blur's sprite MotionBlur's (the corners a
quarter pixel before pixel 0, U from a quarter texel over the 816 columns, V over half the rows:
every phone frame's record in the bench's dumps); DISPLAY 3040x1440 for the GS's 816 x 224 (one
DISPLAY texel a SCENE texel across, two a GS row down); the snapshot SCENE's own colour after the
swap. `fx_straight_mblur_ps` draws 3038 x 1438 at 1,1 (`rd: fx straight: the motion blur drawn by
fx_straight_mblur_ps over 3038x1438 at 1,1 of 3040x1440 (4368644 texels; 4 rects beside it by
fx_mblur_gather_ps, 8956 texels)`), and `fx_mblur_lean_ps` takes that inside where its gate holds.
Per texel: the GS position (a divide by the target's scale, a floor, the origin's round), U and V
(`gs_div_trunc_rcp`: a conversion, a product by the reciprocal, an integer multiply, the
remainder's compare and step, the sign; the product (X - x0) (u1 - u0) another integer multiply),
the source's scale and crop (a product and a round each), then four loads of DISPLAY at (0,0) to
(1,1) from the base texel, the GS bilinear across then down with each step truncated, MODULATE by
RGBAQ (the identity at 128), the snapshot's load, the lerp by FIX / 128 (32 or 36 on the phone),
alpha 128. The fractions at the play's scale: fu only 0, 1, 2, 14 or 15, fv 8 to 14
(build-host's margins.py), so every texel needs all four taps; the GS's bilinear at the GS's
resolution reproduced at 1:1 (DISPLAY is the window-size picture, not a magnified one).

**Why three gathers.** `fx_mblur_gather_ps` (MB2) reads the same four texels as three gathers (R, G
and B at the corner they share) because the GS bilinear needs the four integers of each channel and
a gather returns one channel of four texels; it is exact for that reason alone. Inside, the
straight-line entries read them by four loads; the gathers draw the 8,956 edge texels only. The
row pricing three gathers against four loads is inside the noise: the fetch count is not the cost.

**What was built.** Each axis of the sample point depends on its own coordinate alone (the sprite
is a rectangle): c.x = su - 8 (in sixteenths of a DISPLAY texel) is a function of the column, c.y of
the row. `rd__mblur_axis_table` computes both over the inside from the DrawCB and the bound
FrameCB, and the next picture's uploads (`rd__mblur_axis_upload`, outside every pass, with the fog's
table) put them in AXIS, an RGBA8 texture of 4096 x 2 (row 0 by column, row 1 by row; the low byte
in R, the high in G). `fx_mblur_axis_ps` reads the two values (one texel of a 2-row texture, the
same one for a whole row of quads) and goes on as `fx_mblur_lean_ps`: no divide, no integer
multiply, no round left. Pinned DXC, the build's flags:

| entry | words | body instructions | fetches | integer multiplies | divides | rounds |
|---|---|---|---|---|---|---|
| `fx_mblur_lean_ps` | 1,735 | 212 | 5 | 4 | 1 | 5 |
| `fx_mblur_axis_ps` | 931 | 103 | 7 (2 of AXIS) | 0 | 0 | 0 |

Its group is rd's group of three textures (`layoutTex3`: t1 DISPLAY, t2 the snapshot, t3 AXIS);
the source is noted by `doBlurSpriteDraw` before the straight-line unit's draw
(`rd__mblur_axis_note_src`), and `rd__mblur_axis_pick` swaps the inside's pipeline and group in
`rd_fx_straight.c` after the lean entry's pick, so the texels and draws are the same. The gate:
`fx_mblur_lean_ps`'s (`rd__post_lean_why`), the table proven, every value 0..65535 and every index
below 4096. A draw whose table is not yet in AXIS (the first picture with these words) keeps the
inside's entry for that picture; the table waits for the next picture's uploads, and goes back to
waiting when AXIS is destroyed or the self-test writes its own into it, so a renderer made again
draws by it from its first picture.

**Exact.** The table's integers are the ones `fx_mblur_ps` computes at every texel of the inside.
The CPU follows its statements one axis at a time (`rd__mblur_axis_c`): fp = (p + 0.5) + vpo as a
float add; the floor's input g = (fp / ts - 0.5) 16 + 0.5 in doubles, required at least
16 (4 ulp(fc)) + 4 ulp(g) from an integer (the GPU's divide is within 2.5 ulp, each of the next
steps one); round(origin 16) and round(u s) where u s is a float are RoundEven of an exact value
(`nearbyint`: the shaders' `round` is `RoundEven` in the SPIR-V); a product u s that is not a float
must lie a 128th from a half (below 65536 its float is within 2^-8); the division is C's
truncation, which `gs_div_trunc_rcp` equals for d in 1..2^24 and |n| < d 2^21 (`gs_math.hlsli`;
the CPU refuses operands outside that). A texel not proven refuses the whole table (the inside's
entry draws). At the phone's play every column and row is proven (the worst slack 0.026 across,
0.007 down), and at the title's 5.9375 x 2.8125 (0.0014 across); at 3040 / 816 without Full pixel
24 columns are not, so that table would be refused. `rd_mblur_axis_test` checks the values against
`fx_mblur_ps`'s statements in C floats at those geometries and 40 random ones, also with the
divide moved two ulps either way and the add and the product rounded to the other neighbour.

Its own start-up check (`RD_CHECK_MBLUR_AXIS`, the last of the start, after the depth's; the
module and AXIS made there) draws the motion blur three times into one random destination
(`fx_mblur_ps` whole; the split, `fx_mblur_axis_ps` over the inside with the case's table,
`fx_mblur_ps` beside it; `fx_mblur_ps` whole again) at SCENE's own size with DISPLAY's when both
are made and neither cropped, at the play's 3.75 x 3.214 (3060 x 1440, the phone's scale before the
crop) and at 2x, three DrawCB forms each (FIX 36 with REPEAT, 128 with CLAMP, 24 with PABE and FBA),
every byte compared; a case whose table is not proven is skipped and named.
`ICO_RD_MBLUR_AXIS=sabotage` moves the test's c.x one DISPLAY texel, so it must refuse. On in a
release candidate (`RD_MBLUR_AXIS_DEFAULT`), off in a release; off for a start after a lost one.

**Not built, and why.**
- The source filtered once into a small intermediate (SOFT5's two steps): DISPLAY is read one texel
  a SCENE texel, so the rows' lerp (exact in a half float, as ROWS) would be SCENE's size, a
  full-target pass of two loads before a full-target pass of two loads and the snapshot's: more
  work, not less.
- Constant weights a column: at 3.75 the columns repeat every 15 (240 sixteenths) and the rows every
  45 rows, but only in exact arithmetic and only at that scale; the period's index is itself a
  divide and a table load. The table holds any scale's weights with no arithmetic.
- The blend by the fixed-function blender with a constant factor: Cd + floor((Cs - Cd) FIX / 128)
  floors a signed product that holds Cd, which no blend factor gives; `rd_mblur_pass.c`'s form of it
  is within 1 level and its gate does not hold on the shown picture (a release keeps it off). The
  probe priced blend on and off alike, so the destination read is not the cost to remove.
  Checked over every Cs, Cd 0..255 at FIX 24, 32 and 36 (build-host evidence blendsplit.py): the
  lerp is R = floor((Cs FIX + Cd (128 - FIX)) / 128), the blender's store rounds to nearest, so the
  shader's half Cs FIX / 128 is 1 level high in 98,304 of the 196,608 cases. Moving the floor into
  the shader by a bias (Cs FIX - 63.5) / 128 is exact in exact arithmetic except where the biased
  source is negative: the Vulkan specification clamps a UNORM attachment's sources and factors to
  [0, 1] before blending ("Blend Operations"), so Cs FIX under 64 (Cs 0 to 2 at FIX 24, 0 and 1 at
  32 and 36) is 1 level apart in 616 cases, and no blend operation adds a negative constant. Where
  it is not clamped the biased sum lies 1/256 of a level from a rounding edge, so it holds only on a
  blender carrying about 16 bits, while the specification promises the destination's precision
  (8 bits here); with 8-bit factors (lavapipe's) it is apart in 51,504 cases. No split between
  shader and blender is exact on every device.
- A per-texel skip where the source and the destination agree: not provable on the CPU.

**Rows and lines.** The rc bench's "the motion blur's inside by fx_mblur_lean_ps (not its table's
entry fx_mblur_axis_ps)" draws the inside by the entry it stands in for (exact, the picture check);
while the table's entry is on, the lean entry's own row is not offered (it would change nothing).
Lines: `rd: mblur axis: the motion blur's inside with its sample points from a table the CPU proves
(...): on (a release candidate's default; self-test passed: ...)`, `rd: mblur axis: self-test of
fx_mblur_axis_ps against fx_mblur_ps whole: passed: N texels the same, M of them by
fx_mblur_axis_ps, at 3040x1440, SCENE's own size, at the play's 3.75x3.214 and at 2x, three forms
each`, `rd: mblur axis: the motion blur's inside drawn by fx_mblur_axis_ps (4368644 texels, 3038x1438
at 1,1; its sample points from AXIS, the table proven for scale 3.7500x3.2143), frame F (flags 0x...,
FIX 36; reported once)`, `rd: mblur axis: the motion blur's table refused: ... (column N; ...)` once a
set of words, a kept reason once each; the 10 s `window: mblur axis: the motion blur: N of M insides
by fx_mblur_axis_ps (I texels), K kept by their entry (...); U tables up`; `--stats`: `stats: mblur
axis on (self-test ...): T of S by fx_mblur_axis_ps, I texels, U tables up`.

## The start-up checks' order

The renderer's start-up checks run in one order, the entries of `RdCheckId`
(`port/render/rd_start_checks.h`): the blend's (the window's first), the VU checks
(`rd_vuprepass_selftest.c`: the skin check, the pre-pass, the zero-area cull, the discard-free
twins, the fast pixel build, the one-pass blend, the lean entries' two-way line, the native draw,
the depth-first split, the lean entries), then `rd_fog_selftest`'s first run: DATE, the effects'
local read, the shadow count, the volumes' stencil entry, the composites, the crack fill's swap
with the fill with list 11 and the lamps inside it (the lamps' pass area, then their list: the
blur fold, the paste, the reduction at 1x and above, the softening's composite, the untextured
draws, the motion blur, the softening fold, the constant fold, the mask, the screen draws above
1x, their forms and fixed taps, the plain and blended sprites, the box, the motion blur's forms
and gathers, then the straight-line entries, after the motion blur's and the blended sprites'
checks whose entries they are held to, then the screen sprites', the fold's and the present's
straight-line entries; they make their modules in their own check), the turn fold and the present turned whole, the fog's depth path, the local read's
timing, the shadow count under MSAA, the stencil cut, the shadow tiles, the fog early, the motion
blur and the aura in SCENE's pass, the motion blur on the local read, the softening's AA0 by pairs
and by quads, the fog fill, the fog's own entry, the shadow count's window, the depth copied
without its stencil and, from one range to the table's end (every check appended there runs in
it), the motion blur's axis table, the last step without SCENE's dead depth and the early twins of
the entries with a discard. The lists of plain checks are run from the table
(`rd__checks_run`); the checks that take a target or hold their file's state are bracketed where
they are called (`rd__check_begin`, `rd__check_end`). A check begun after a later one of the same
round is said: `rd: start-up checks: out of order: shadow count begun after fog`. The re-runs at a
new SCENE size keep the same order in a round of their own: the blend's, then `rd_fog_path.c`'s
list `kSceneRerun`, every check whose verdict holds at the SCENE size and scale it drew at and no
other (a case at SCENE's own size, a fit or a window chosen by the steps, a table, a gate measured
within a level): the shadow count, the glow's paste, the reduction, the motion blur's entry, the
softening fold's gate, the constant fold, the mask, the motion blur's forms and gathers, the fog's
depth path, the count under MSAA, the softening's AA0 by pairs and by quads, the fog fill, the
fog's own entry, the count's window, the motion blur's axis table, the last step's dead depth and
the glow's two passes. Every other check keeps the start's verdict: exact by construction at any
scale, a property of the device, or off in a release. `tools/check_scene_rerun.py`
(`scene_rerun_gate`) fails a check of the table that reads SCENE's target and is neither in that
list nor in the gate's own list of reasons.

A check's replays are not play's: while another unit's check runs (`rd__checks_quiet`, the
innermost check open), the motion blur's axis table, the lean paste and motion blur entries and
the untextured screen draws' entry count nothing and spend none of their "reported once" lines, so
a refusal those replays meet (a check before theirs, the unit still held) is neither logged as
play's nor counted in the 10 s lines, and the first real one in play is still said. Their own
checks count as before.

Each round ends with two lines (three in the first round where the rule is watched):
`rd: start-up checks: 56 of 57 in the fixed order (rd_start_checks.h) at SCENE 3040x1440 texels
(every one) | 0 out of order | 0 made or drawn by a unit during another's check, 9 outside every
check before the unit's turn`; where checks ran at two sizes the size line names each run of
them (`3040x1286 texels (blend to depth first: 11), 3040x1440 texels (DATE to fog fill: 40)`).
`rd: start-up checks: their times (ms of its own, the checks inside it apart; what it made): blend
13.9, VU skin check 30.0, ..., native draw 1003.8 (9 pipelines), ... | 4908.0 ms in all`: each
check's own time, the pipelines made or asked for, the buffers and the modules made while it ran,
so their cost on a phone is read from one line. Nothing is removed. In the start's round a
check of the table with a function of its own that no range reached is named:
`rd: start-up checks: never begun in the start's round though run from the table (no
rd__checks_run range reaches them, their units never decided): tail depth` (the last step's
dead-depth check sat in the table outside every range, so its unit stayed held on the phone;
`rd_start_checks_order` fails on that line and requires the table's last checks in the times line).

The turn rule (lesson 8: one unit's modules made at start were followed by another path's check
failing on the phone, cause not found): a shader module made, a pipeline made or asked for, or a
draw through a pipeline whose module belongs to a unit (its own entries: `vu_np_lean_*`,
`vu_native_*`, `sprite_a1x_*`, `fx_box9x13_ps`, `fx_mblur_*`, `sprite_comp_*` and the rest past
the shader table's count) is the unit's own only while one of its checks runs or after its last
check ended. Anything else is a violation, watched in a release candidate's build and a debug
build (and under the tests' `ICO_RD_CHECKS_WATCH=1`) until the first round ends: during another
unit's check one line at once, naming both: `rd: start-up checks: vu lean made or asked for a
pipeline of vu_np_lean_nd_ps during the native draw check, between its own checks (reported once
a unit and check)`; outside every check (the renderer's start, the pipeline set) one line at the
round's end: `rd: start-up checks: made or drawn before the unit's turn outside every check (the
renderer's start, the pipeline set): vu lean 8 modules (vu_np_lean_nd_ps first); a1x 1 module
(sprite_a1x_ps first); ...`. Today most of the units past the shader table's count make their
modules in their init at the renderer's start (`rd__a1x_hw_init` and its kind), so that line lists
them; moving each module into its own check is each unit's change. The counters are one atomic
load a draw while no round is open and the watch is off. Tests: `rd_start_checks` (no device) and
`rd_start_checks_order` (the game's order on a fixture; the lean entries' mutant `=leak` named).

The bench's variants switch a unit off and back at every row, and each switch wrote the unit's
state line again (a phone run of a release candidate: "a1x: screen draws above 1x ...: on (the build's default; self-test
passed ...)" 19 times, the reduction's 54, the motion blur's and the untextured draws' 53, the
plain sprites' and the blended sprites' 47, the softening's 37); the self-tests themselves ran once
each (once a SCENE size for the blend, the shadow count and the fog). While the bench switches,
a line already written once since is not written again (`rd_log_repeat.c`: `rd__log_repeat_quiet`,
`rd__log_repeat_drop`), with one note the first time.


## A failed check's diagnosis

`port/render/rd_check_diag.c` (`rd_check_diag.h`). On the Pixel 4 XL the native draw's start-up
check and the lean entries' failed together in two release candidates, each time on the first start
after the install (the pipeline cache new): the reference's LERP-blended `vu_np_ps` pass left its
cell without depth, so the depth probe's colour shows there (the native draw's check: the lerp case
and the cut cases differ over their whole area, 240 levels; the lean entries' check: 9581 texels of
the lerp cell, the first `1EBBF07F` without the entries, the probe's own colour). The same build
passed on its next start, the cache warm, and other first starts passed. The two-way line showed the
lean modules are not the cause (the native draw's check failed the same without them made), and the
logs cannot tell whether that pass was drawn with other words, through another pipeline, through a
pipeline the driver built wrong on that start, or not at all. A failed comparison now says so,
once a run, on any build (nothing runs unless a check failed):

- the passes of the two replays compared (every VU pass `rd__vl_pass` sees: its key's words, the
  pipeline id bound, the DrawCB's mode words and ALPHA word), and the count of passes apart in a
  key's or a DrawCB's words (the entry a turn took left out) and of pipeline ids bound for two keys:
  `rd: native draw: start-up check failed: its replays' passes, the reference's and the native
  draw's: N and N passes, 0 apart in a key's or a DrawCB's words but the entry, 0 pipelines bound
  for two keys | the reference: 1: vu_np_ps vs V program P blend B ... pipeline 0x... mode ... | the native draw:
  ...`,
  and `rd: vu lean: self-test failed in the reference arm: its replays' passes with the entries and
  without: ...`;
- the frame drawn again through pipelines made again from the same descriptions
  (`rd_bench_pipes.h`: every bind of a cached pipeline turned), without the driver's pipeline cache
  and through it, each held to the other arm's picture: `rd: native draw: start-up check failed:
  74014 of 4377600 pixels apart | the reference drawn again without the driver's cache: N of
  4377600 texels apart from the native replay's picture (B binds turned to P pipelines made again,
  0 failed), M from the reference's first | through the driver's cache: ...`;
- the lean entries' check also draws its frame without the depth probe and gives the first
  differing texel both ways: `rd: vu lean: self-test failed in the reference arm: 9581 of 3040x1440
  texels apart, the first at texel 2089929: without the depth probe texel 2089929 is 38966245 with
  the entries, YYYYYYYY without (...) | the frame without the entries again without the driver's
  cache: ... | through the driver's cache: ...`.

How to read them: passes or words apart, or one id for two keys, is the renderer's; the frame drawn
again without the driver's cache the same as the other arm's (0 apart) while the one through it is
not, the binary the driver kept on that start; both the same, the pipeline objects the check drew
with; neither, not the pipelines (the words then say what). Without the probe a texel at the clear's
colour (`20304080` in the lean entries' frame) was not drawn; one drawn, with the probe's colour in
the check's own picture, was drawn without its depth. Tests: `rd_check_diag` (no device),
`rd_vu_lean_sabotage` and `rd_native_selftest` (their sabotaged failures: the lines, passes alike,
the frame drawn again as far from the other arm as the failure counted, binds turned).

A later cold first start failed both checks again, and its lines showed the reference drawn again
through pipelines made again, one at a time, both ways, gave the native replay's picture exactly
(0 apart) while the reference's first replay was 8520 texels from it, all in the mixed cells; the
lean entries' frame without the entries, drawn again so, gave a third picture. That leaves two
readings the lines could not tell apart: the pipeline objects the check drew with (made in batches
on the workers while the driver compiled cold) drawing otherwise than objects made one at a time,
or a replay that follows another frame (the gathering replay, the frame without the probe)
drawing otherwise whatever its pipelines. So the lines now also say:

- how each bound pipeline was made, at the end of each pass's words (`made alone at its first use
  in 512.7 ms`, `made in a batch of 4 on 4 threads in 0.0 ms`, `made in the twins' queue's batch
  of 7 on 4 threads`, `made in the background set's batch of ...`, `made how not known`);
- the native draw's check: the reference drawn again with its own pipelines (none turned) right
  after the native replay, and again after a gathering replay of the frame as the check's own came
  after one: `| the reference drawn again with its own pipelines: N of 4377600 texels apart from
  the native replay's picture, M from the reference's first | after a gathering replay as the
  check's own: N of 4377600 texels apart from the native replay's picture, M from the reference's
  first | without the driver's cache: ...`;
- the lean entries' check: the frame without the entries again with its own pipelines after the
  frame without the probe, held to both arms' pictures, and the pipelines made again held to the
  picture without the entries too: `| the frame without the entries again with its own pipelines
  (after the frame without the probe): N from the picture with the entries, M from the one without
  | without the driver's cache: N of 4377600 texels apart from the picture with the entries (...),
  M from the one without | through the driver's cache: ...`.

How to read the new parts: the reference again with its own pipelines 0 from its first replay
(and the pipelines made again 0 from the other arm's), the pipeline objects draw it so, and their
words say how they were made; 0 from the other arm's picture, the objects are right and the first
replay after the gathering one drew otherwise (the "after a gathering replay" part then repeats
the first replay's count); in the lean entries' frame, its own pipelines 0 from the picture
without the entries while the ones made again are not, the objects; neither 0, the replay after
another frame.

### A check's pipelines made before it draws

A lean entry's pipeline (the lean and premultiplied passes' entries, `rd__vl_pass`,
`rd__vpm_pass`) is asked for through the twins' queue (`rd__pipeline_twin`): never made in the draw,
the pass drawn by `vu_np_ps` (or `vu_ps`) until the queue makes it, between pictures. A check's
gathering replay never reaches that hook for a pass whose own pipeline is not made yet (a VU pass
without a pipeline is not drawn, `rd_replay_vu.c`), and the check's frames are new, so on a start
whose start-up set has not run its keys are first queued by the replays after the gathering one.
The queue's step makes them only while a unit that asks through it is on in play (the lean
entries, the discard-free twins, the fast build, the one-pass blend, the premultiplied entries once
on); while the premultiplied entries' own check runs that unit is held, so with the lean entries
off (their check failed, or off), and the twins, the fast build and the one-pass blend not
applicable on a device with dual-source blending, nothing made them: the check drew fifteen of its
sixteen entries' passes through `vu_np_ps` and said "failed: not tested (..., not made 15)", off for
the run. A start whose lean check passed made them through the lean unit's turn.

Both checks now make their frame's queued keys at once and wait for them
(`rd__pipeline_twin_make_all`, whatever unit is on), drawing the frame again until a replay queues
none (four at most), so every pipeline the compared replays bind is made before they draw; their
verdicts say in how many replays (`its entries' pipelines made in 3 replays`). Where a compared
replay still drew a pass for want of its entry's pipeline, the queue is made again and the arms
drawn a second time; if one still did, the check gives no verdict on the entries: `held (self-test
not run: pipelines not made (N passes drew through vu_np_ps for want of their entry's pipeline
after R replays that made them and 2 draws of its arms; ...); tried again at the next start:
nothing turned until it passes)`, the modules released. A pipeline the device refuses is its
fault line as before (off for the run), not this. The native draw's own pipelines are made in the
draw (`rd__get_pipeline`), the reference's gathered and made before its replays: neither check
drew a pass without its pipeline. Tests: `rd_vu_pm_unmade`, `rd_vu_lean_unmade` (the tests'
`ICO_RD_TWIN_FAKE_UNMADE=once`: the keys not named by the gathering replay and the first waited
make making nothing, as on the phone, with the lean entries off for the premultiplied one: the
check waits and passes) and `rd_vu_pm_nevermade`, `rd_vu_lean_nevermade` (`=1`: held, not run,
never failed, nothing through the entries).

## The fog inside SCENE's pass on the Pixel 4 XL's bench

The evidence for the fog inside SCENE's pass ([RENDER_PERF.md](RENDER_PERF.md#the-fog-inside-scenes-pass)):
on in a release candidate, off in a release until the owner rules. A release candidate's bench on
the Pixel 4 XL (Enhanced 3040x1440, Full pixel, motion blur and softening off) timed its row the
other way, "the fog in its own pass (not inside SCENE's pass)", against each frame's baseline (the
fog inside the pass). GPU ms a picture are the bench's `gpu_ms` medians; the passes and MB are the
row's `d_passes`, `d_loaded_mb` and `d_stored_mb` against the baseline. A positive difference is
what the fog inside the pass saves.

| frame kind | frame | frame rate | baseline GPU ms | own pass GPU ms | difference | passes | MB loaded / stored |
|---|---|---|---|---|---|---|---|
| a dark picture | 813 | 60 | 45.84 | 53.19 | +7.35 | +2 | +54.31 / +54.31 |
| a dark picture | 813 | uncapped | 46.05 | 49.69 | +3.64 | +2 | +54.31 / +54.31 |
| the boat | 2827 | 60 | 33.85 | 38.71 | +4.86 | 0 | 0 / 0 |
| the boat | 4435 | 60 | 39.44 | 44.44 | +5.00 | +2 | +54.31 / +54.31 |
| the boat | 4442 | 60 | 39.80 | 44.90 | +5.10 | +2 | +54.31 / +54.31 |
| the boat | 4533 | 60 | 26.64 | 26.09 | -0.55 | +2 | +54.31 / +54.31 |
| the boat | 3022 | 60 | 22.08 | 22.09 | +0.01 | 0 | 0 / 0 |
| the boat | 3554 | 60 | 22.53 | 22.55 | +0.02 | 0 | 0 / 0 |
| a lamps picture without a shadow volume | 405 | 60 | 41.99 | 42.02 | +0.02 | 0 | 0 / 0 |
| a lamps picture without a shadow volume | 415 | uncapped | 40.70 | 40.75 | +0.05 | 0 | 0 / 0 |
| a lamps picture without a shadow volume | 951 | 60 | 49.26 | 50.40 | +1.14 | +2 | +54.31 / +54.31 |
| a lamps picture without a shadow volume | 1150 | 60 | 52.26 | 52.70 | +0.45 | +2 | +54.31 / +54.31 |
| a lamps picture without a shadow volume | 1195 | 60 | 52.94 | 53.44 | +0.50 | +2 | +54.31 / +54.31 |
| a lamps picture with a shadow volume | 626 | uncapped | 35.73 | 36.81 | +1.08 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 43 | 5775 | 60 | 22.88 | 22.39 | -0.49 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 43 | 5775 | uncapped | 22.89 | 22.41 | -0.48 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 43 | 6147 | 60 | 33.23 | 34.05 | +0.83 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 43 | 6184 | 60 | 33.40 | 34.17 | +0.78 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 43 | 6275 | 60 | 31.59 | 32.37 | +0.77 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 45 | 6933 | 60 | 27.28 | 27.53 | +0.25 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 45 | 6922 | uncapped | 26.48 | 26.29 | -0.19 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 45 | 7856 | 60 | 32.10 | 32.40 | +0.30 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 45 | 9857 | 60 | 39.35 | 39.85 | +0.50 | +2 | +54.31 / +54.31 |
| the hall cutscene of stage 45 | 9907 | 60 | 28.18 | 28.58 | +0.40 | +2 | +54.31 / +54.31 |
| the first room (stage 3) | 12361 | 60 | 30.48 | 31.20 | +0.72 | +2 | +54.31 / +54.31 |
| the first room (stage 3) | 12281 | uncapped | 29.63 | 29.94 | +0.31 | +2 | +54.31 / +54.31 |
| a play picture with the effects | 4242 | 60 | 23.59 | 23.30 | -0.29 | +2 | +54.31 / +54.31 |
| a play picture with the effects | 4240 | uncapped | 15.43 | 15.43 | -0.00 | 0 | 0 / 0 |
| the first room in play | 12626 | 60 | 23.58 | 22.87 | -0.71 | +2 | +54.31 / +54.31 |
| the first room in play | 12624 | uncapped | 23.63 | 22.99 | -0.64 | +2 | +54.31 / +54.31 |
| the deja vu scene | 11527 | 60 | 20.97 | 20.87 | -0.10 | 0 | 0 / 0 |
| the deja vu scene | 11527 | uncapped | 21.02 | 20.99 | -0.03 | 0 | 0 / 0 |
| the deja vu scene | 11866 | 60 | 45.38 | 45.38 | -0.00 | +2 | +54.31 / +54.31 |

One more row (a lamps picture with a shadow volume, frame 626 at 60) has no GPU time and is left
out. Where the row changes the passes (+2: the fog's own pass and the one begun again after it)
the fog inside the pass also spares 54.31 MB loaded and 54.31 MB stored a picture. Read as GPU
time: on 5 of the 33 rows the fog inside the pass saves 3.64 to 7.35 ms (the dark picture 813,
the boat's 2827, 4435 and 4442); on the other 28 the difference is -0.71 to +1.14 ms, the
traffic spared included. The boat's 2827 saves 4.86 ms with no pass or traffic difference
counted; what that time is the table does not say. Nothing here is a release default: the
ruling is the owner's.

## The fog's depth read in place

`port/render/rd_fog_ro.c` (`rd_fog_ro.h`). Where fog early draws the fog inside SCENE's pass, the
pass it lies in neither writes SCENE's depth nor its stencil on the frames the phone logs (the
per-draw Z write of the pass audit: no Z-writing draw in that pass in any of the 16 Pixel 4 XL
frames). There that pass is begun with its depth read-only (`RhiDepthAttachment.readOnlyDepth`:
both aspects loaded, neither stored, the texture in `RHI_STATE_DEPTH_READ`) and the fog samples
SCENE's depth itself, where `RhiLimits.depthSampledReadOnly` allows it ([RHI.md](RHI.md)):

- **held**: the pass fog early would take its copy at (`beginPass`, `rd__fog_early_take`) is
  begun read-only and no copy is made: one full-target depth copy and one depth store fewer a
  fogged picture;
- **here**: a fog fog early keeps as before because the fog reads the depth in place (no pass on
  SCENE's depth began after its last write: the boat's stage 41 frames) draws in a pass with the
  depth bound read-only, and the draws after it stay in that pass: the fog's own pass (a colour
  load and store) and the depth's store are not drawn.

**Exact.** The fog reads the same depth bytes (no draw of the pass writes them; the copy was of
the same bytes); the draws test the same depth; a store of unchanged bytes is not made. The
stencil is loaded and not stored, tested by what tests it, written by nothing.

**The plan** (`rd__fog_ro_scan_step`, pure, fed by the store plan's walk through fog early's
scan): after the frame's first fog, up to the first draw that certainly ends SCENE's pass (one
into another colour target, or on SCENE's colour without its depth), a Z-writing draw on SCENE's
depth, DATE or PRIM.AA1 on it, a shadow command, a clear of SCENE, a copy, an exact blend, a point
upscale or a command the plan does not know refuses, by its reason; before the fog a stencil
write at or after the pass's begin refuses. A refused frame keeps today's path (the copy, or the
fog's own pass), counted. The walk's guard (`rd__fog_ro_breaks`, `bindDrawEx`): a draw that may
write the depth or stencil (ZWRITE on with the depth bound, DATE through the stencil, the shadow
tiles' marks, PRIM.AA1) meeting the read-only pass ends it and begins its own, counted and logged
(the plan would have missed a path); a held fog whose read-only pass ended before it then takes
the here form or today's.

**Not the earlier conclusion.** The read-only pass was looked at before and set aside because
"the pass must end at the fog": `fx-phone-4657` has Z-writing draws in lists 4-6 after the fog,
and a Vulkan 1.1 device was thought to store a read-only depth all the same. Both are handled
here rather than assumed away: the plan reads each frame and keeps today's path where a draw
after the fog writes the depth before SCENE's pass ends (counted as `a draw after the fog writes
SCENE's depth in the pass`), and the capability is given only where the depth's store op NONE is offered
(the Pixel 4 XL's VkRenderPass path logs `read-only depth stored with STORE_OP_NONE`).

**The Vulkan side.** The attachment and the sampled image are the same image in
`DEPTH_STENCIL_READ_ONLY_OPTIMAL` (`RHI_STATE_DEPTH_READ` and the sampled depth's state map to
it), on dynamic rendering and on a VkRenderPass (whose key holds the layouts); the fog's bind
group samples the depth aspect of the same view the sampled depth uses; both aspects loaded
(`LOAD`: a clear or `DONT_CARE` load is a write) and stored with `STORE_OP_NONE`; the fog's
pipelines test ALWAYS and write neither depth nor stencil (`rd__fog_early_keys_of`), and no
pipeline of the pass writes either (the plan and the guard). That is what the registry's
`VUID-vkCmdDraw-None-06886`, `-06887`, `-10796`, `-10797`, `-12339` and `-12340` ask for. On
OpenGL (a feedback loop), D3D11 and D3D12 (not wired) the capability is off and the copy stays.

**Where.** The capability, fog early on (its switch and self-test: the read in place rides it,
so in a release it is on only where fog early is, [RENDER_PERF.md](RENDER_PERF.md#the-fog-inside-scenes-pass)), the
fog's depth read in place (not the copy, the buffer or the local read; no forced depth copies;
SCENE's depth sampleable), single-sampled, the fixed-function blend. On by default behind its
own start-up self-test. `ICO_RD_FOG_RO=0|1|sabotage|wide` is the tests' switch
([TESTING.md](TESTING.md)); no setting.

**The self-test**: fog early's frame replayed a third time with the read in place forced on
(the first two with it off): list 4's pass begun read-only, the fog reading SCENE's depth in it;
SCENE read back at the same 16 x 16 grid must equal the replay with fog early off byte for byte,
with the fog read in place once and held. `ICO_RD_FOG_RO=sabotage` makes that arm's fog read 0
for the depth, so it must refuse.

Lines:

```
rd: fog in place: on (self-test passed: SCENE the same at 256 texels of 3042x1440 both ways, the fog reading SCENE's depth in list 4's read-only pass; the build's default, behind the self-test)
rd: fog in place: off for the run (self-test failed at texel N of 256 (D differ): RRGGBBAA for RRGGBBAA): the fog's depth copied as before
rd: fog in place: not applicable here (not applicable: the device has no read-only depth sampled by its own pass): the fog's depth copied as before
rd: fog in place: the fog read SCENE's depth in its read-only pass (held, command C, the pass begun at fog early's copy point: no depth copy, no depth store; reported once)
rd: fog in place: the fog read SCENE's depth in its read-only pass (here, command C, WxH: the fog's own pass and the depth's store not drawn; reported once)
rd: fog in place: a draw that may write SCENE's depth or stencil met the read-only pass at command C (list L): the pass ended there (N so far)
window: fog in place: H held, E here (H depth copies and H+E depth stores not made, E fog passes not drawn), K by today's path (reasons); M read-only passes ended by a write
```

`rd_replay_tool --stats`: `stats: fog in place on|off|not applicable (self-test <words>): H held,
E here, K by a copy or its own pass[, the last: <why>]`. The rc bench has a variant each way
(`the fog by a copy of the depth (not read in place)`), exact. Tests: `rd_fog_ro` (CPU),
`rd_fog_ro_ab` and `rd_fog_ro_sabotage` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)).

### Two of its tests judged as the draw is drawn

On the stage 42 boat frame `worst-42-4436` (and the lamps' `worst-1-1151`, the hall's
`worst-43-6148`) the plan refused every picture with `a stencil write (DATE, PRIM.AA1 or a shadow
command) in the pass`, and the fog took fog early's depth copy: one 3042 x 1440 D32S8 copy a
picture. The refusing test was the stencil test before the fog: the shadow composites of list 3
lie between the pass's begin (fog early's copy point) and the fog and draw with DATE, and the plan
counted every DATE draw as a stencil write. It protects the read-only pass from a draw that writes
the stencil bit, but only the stencil form of DATE writes it (`prepareDrawEx`: with
`RdProfile.dateStencil` off, as on Arm, Qualcomm and Apple GPUs (`rd_date_cut.c`), DATE takes the R8 snapshot or
the uber read, neither of which touches the stencil). The test now counts DATE as a stencil write
only where the profile's DATE path is the stencil bit (`RdFogRoScan.dateStencil`); PRIM.AA1 and
the shadow commands still count, and the guard (`rd__fog_ro_breaks`) already judged DATE by the
draw (`DrawSetup.dateStencil`).

The second test the hand-back before this named, list 5's Z write after the fog, does not refuse
on these frames: the walk's state for every list 4-6 draw there has the Z write off (`RD_ZWRITE_OFF`
is 1; the lists' `w1` is that). It is narrowed all the same, to what it protects: a VU draw whose
GS Z write is on writes no depth where its alpha test fails at every pixel by the As range the
alpha plan plans it under and its AFAIL writes no depth (KEEP, FB_ONLY, RGB_ONLY; no DATE, no
PRIM.AA1, the alpha plan on: `rd__fog_ro_alpha_no_zw`), because the plan then drops the passing
pixels' pass, the only one with the Z write. The walk takes the range from the same frame, mesh
and state (a texture whose alpha it does not know yet gives the full range, so a Z write); the
guard takes the draw's own range (`rd__fog_ro_draw_range`, from `doVuDraw`), and `vuDraw` checks
the planned passes (`rd__fog_ro_pass_check`: a pass with the Z write planned inside the read-only
pass is logged as an error; none on the three frames). A walk verdict made stale by a texture
changed after the walk can only end the read-only pass at the guard (counted), never write into it.

**A pass that would end before the fog.** With the DATE test narrowed, a frame whose SCENE pass
ends between fog early's copy point and the fog (`fx-puddle-0200`: list 4 draws its water into
targets of its own there) would begin the read-only pass, lose it before the fog and fall back to
the fog's own read-only pass: a copy fewer but a pass more. The narrowed plan refuses such a frame
with its own reason (`SCENE's pass ends between its begin and the fog`, `RD_FRO_ENDS`): a draw into
another colour target or on SCENE's colour without its depth, a copy, a shadow command, SCENE's
clear, or a DATE draw that follows a draw without DATE (its R8 snapshot may be taken again, which
ends the pass; DATE draws in a row, the composites, share one), after the pass's begin and before
the fog. Today's tests never met this: the DATE test refused first.

**Where a device rule forbids it** nothing changes: no read-only depth sampled by its own pass
(`RhiLimits.depthSampledReadOnly`: OpenGL's feedback loop, D3D11, D3D12, a Vulkan device without
`STORE_OP_NONE`) keeps the copy with the start line's `not applicable` reason, and a stencil-form
DATE device still refuses by the stencil test.

**Result** (lavapipe, the Pixel 4 XL's matched setting, `--repeat 4`, `ICO_RD_FOG_RO=wide`
against the default): on all three frames the copies a replay go from 2 to 1 (the fog's depth
copy gone, the fog `held` in its read-only pass), the same 19, 20 and 19 passes and the same draws,
and the presented picture the same bytes. On the fixtures of `fog_early.txt` at the Pixel 4 XL's window
(`--repeat 2`): `fx-lightning-0300`, `fx-phone-4657` and `fx-deja` a copy fewer, the same passes;
`fx-puddle-0200` refused by the pass's end (unchanged); `fx-boot-0400` already read in place
(here); every picture the same bytes. The rc bench's pair (exact, effects family) prices it on
the phone: `the fog's depth read in place where the narrowed tests allow it (list 3's DATE draws
and list 5's Z write judged as drawn)` and `the fog's depth copied where today's tests refuse the
read in place (every DATE draw a stencil write, the GS's Z write)`, each counting the fogs the two
verdicts differ on (`rowReplaced`; on the boat frame 2 in 2 timed replays each, the picture check
0 differing). `ICO_RD_FOG_RO=wide` is the tests' switch for today's tests. Lines:

```
rd: fog in place: read in place (held, command 1460) where today's tests copy the depth: they refuse it for a stencil write (DATE, PRIM.AA1 or a shadow command) in the pass (command 1470), the narrowed ones find no write there (DATE takes the R8 snapshot or the uber read on this device: no stencil bit written; by the narrowed DATE alone: read in place; reported once)
rd: fog in place: the depth copied by today's tests (a stencil write (DATE, PRIM.AA1 or a shadow command) in the pass, command 1460; ICO_RD_FOG_RO=wide or the rc bench's row) where the narrowed ones read it in place; reported once
rd: fog in place: error: a pass with the Z write planned inside the read-only pass at command C (list L; N so far): the narrowed tests' Z write rule missed a path
```

Tests: `rd_fog_ro` (CPU: the narrowed DATE, the Z write as drawn, the pass's end before the fog),
`rd_fog_ro_narrow_ab` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## The crack fill inside the reduction

Tried and removed. The fill was drawn inside the reduction's hardware sprite (list 12) by a
`sprite_reduce_ps` form that tested each footprint texel with `crack_at` on SCENE's depth, so the
fill's copy and pass went. That moves the fill after lists 7-11, which is only safe where nothing
reads SCENE's colour in between: the softening, the glow's and the aura's snapshots, the depth of
field and the flare all do, and filling after them spreads each crack into its neighbours (the
host A/B measured 33 levels at the crack pixels and 38 beside them after the softening's taps).
In all 16 frames read from the Pixel 4 XL such a reader snapshots SCENE after list 7, so the
form was refused in every frame and never drawn. The refusal is necessary for the goal, so the
form cannot be taken in these scenes. `rd_png_diff`, its A/B's reader, is kept.

## The shadow composites as one draw

Tried and removed. A shadow's three composites into SCENE (list 3: SHADOW2, SHADOW1, SHADOW0, each
a LERP under the alpha test and DATE) were drawn as one draw by a shader that folded the three
levels' LERPs into one dual-source blend (`Cs + Cd c1`), within 2 levels of the three blends, with
a start-up self-test against the device's own three draws. On the Pixel 4 XL the self-test passed
(SCENE within 2 levels at 3040x1440, 252292 texels over 1 level), and the rc bench's row "the
shadow composites one by one" against the one draw, over sixteen lamps, boat, halls and stage 40
frames, read from -2.1 to +0.5 ms a frame, of both signs, from -0.85 to +0.47 ms
where its three rounds agreed on a sign: nothing measurable. On lavapipe the self-test failed by 3
levels (a blender that rounds each product apart has no bias within 2), so the unit was off there
and its A/B could not run. A unit that pays nothing on the phone and cannot be held to its bound
on the test device was removed whole, its shaders, bench row, start check and tests with it.

## List 0's opaque draws front to back

`port/render/rd_f2b.c` (`rd_f2b.h` holds the rule in full). Lavapipe's pipeline statistics of the
Pixel 4 XL's sixteen bench frames, replayed at the phone's setting (Enhanced 3040x1440, Full
height, Full pixel, the Adreno profile), give list 0's world draws (its pass less the shadow
volumes) these counts per frame: 4.2 to 5.0 fragments shaded per covered pixel in the lamps'
room, 2.5 in the hall of stage 43, 1.3 to 3.0 in stage 45's, 1.7 to 2.5 on the boat; of the
fragments that pass the depth test and write it, 23 to 68 % are written over by a nearer one
later. In the hall of stage 43, 71 to 86 % of the shaded fragments are drawn by the discard-free
entry (`vu_np_lean_nd_ps`, its depth tested before the shader, `rd_nodiscard.h`), so the order of
the draws decides how many of them are shaded.

The unit draws runs of list 0's opaque draws nearest first, only where the order cannot change a
byte:

- a draw joins a run when it has no blending, no DATE, no AA1, a whole colour mask, the depth test
  GEQUAL or GREATER with the Z write, an alpha test the alpha plan proves passing for every As it
  can give, an image (not a target) as its texture, a mesh program clipped by region or scissor
  whose stream's box lies wholly in front of the eye, and the targets of the run's first draw;
- under those, a pixel's colour and depth are those of its nearest fragment whatever the order,
  except between fragments of two draws at one Z; two draws change their order only where their
  GS Z bounds or X/Y bounds are apart (each widened by 2^-12 of its size and two units), so no
  pixel holds one Z from both;
- the state commands move with their draw, and the run is kept in the game's order unless every
  draw then has the state it had and the run ends in the state it ended in.

The bench (a release candidate) prices it both ways in the scene family: nearest first, and
farthest first (the same rule, the order's other end). It is off in play until its rows are read
on the phone. Tests: `rd_f2b` (the rule on a pixel model), `rd_f2b_ab` (the same bytes on the
fixtures of `port/render/test/fixtures/lists/f2b.txt`, draws moved), `rd_f2b_sabotage` (each
reordered run's last draw left out: the pictures differ).

## List 0's raster and depth cost

On the Pixel 4 XL's bench frames, list 0's world draws cost 0.26-0.43 ns per rasterised
fragment. The shadow volumes' stencil samples cost 0.04-0.06. The floor rows show list 0 costs the
same depth-only, untextured or as drawn.

What the two have in common and what tells them apart (the code):

- **Same pass, same depth.** SCENE's depth is RHI_FMT_D32F_S8, backed by D32_SFLOAT_S8_UINT on the
  phone (the log's `depth D32F attachment: yes`; rhi/vk/vk_device.c vkr_choose_depth_stencil). The
  format is chosen once at device creation, so a bench variant cannot change it.
- **Same direction.** Every draw of list 0's pass compares GEQUAL, the volumes included, so the
  pass never changes direction. The freedreno LRZ notes
  (docs.mesa3d.org/drivers/freedreno/hw/lrz.html) name a direction change as what disables LRZ
  for the rest of a render pass. No list-0 shader writes its depth: blit.hlsl alone outputs
  SV_Depth.
- **Stencil.** The world draws do not test or write the stencil: rd_pipeline.c turns the stencil
  test on for the DATE and volume modes only. A stencil write mask of 0 on them would change
  nothing.
- **What differs.** A world fragment runs a pixel shader with varyings and writes colour and
  depth. A volume sample runs no colour output (date_clear_ps, colour writes off) and writes
  stencil alone. The world draws with a discard and the Z write (the alpha test's split forms)
  need a late depth test for themselves.

The rc bench's floor rows that split this, list 0's state changed at the walk (rd_floor.c), are
all priced:

- `floor A, list 0 without its Z write, its depth test kept`;
- `floor A, list 0 with neither depth test nor Z write: every fragment shaded`.

The fixed-cost rows (rd_cost_rows.h):

- the fog's table sprite with its draw left out, and under a one-pixel scissor. In both, its
  pass, its table's copy and the crack fill are kept, which names its pass break apart from its
  pixels;
- the DATE snapshot's pass not drawn, with SCENE's pass left open;
- the reduction's texture read by one nearest tap (a bound).

## The shadow volumes' depth bounds

On by default (`RD_VOLUME_BOUNDS_DEFAULT` 1 in `port/render/rd_volume_bounds.h`) under Vulkan where the device offers the `depthBounds` feature and the start-up self-test passes; the same bytes.

**Why the volumes cost what they do.** The shadow count draws one closed prism a caster triangle (`Shadow.c`'s `emitVolumeStrip`: eight triangles over six corners), each strip as two draws (increments and decrements, `INCR_WRAP` and `DECR_WRAP` under write mask `0x3F`, Z GEQUAL, no colour, no depth write) in SCENE's open pass. The vertex work is small: at most 6,776 triangles a picture in at most 20 draws over sixteen pictures the Pixel 4 XL kept as its slowest (replayed at its 3040x1440 setting on lavapipe with an occlusion query on each volume draw). The fill is not: the lamps picture's ten draws passed the depth test at 98,977,197 samples, 22.6 times the picture's 4,377,600, because the prisms of one caster overlap and reach far past what they shade (the volumes' box runs to GS row 2496, the picture ends at 2272).

**What is cut.** Where every fragment of a closed prism passes the depth test (the stored depth below the prism's least depth), or every one fails it (above its largest), the prism leaves the stencil as it found it: its triangles' signed coverage sums to 0 at every sample. The depth bounds test drops a fragment where the stored depth lies outside a range set before the draw, before the stencil operation, so each group of closed prisms, drawn with its own range, keeps only the pixels its depth range crosses. `rd_volume_bounds_plan.c` tags each strip's triangles back into their prisms (`rd_shadow_tris`'s tags), takes a prism as closed when all eight triangles are there, each is wide enough that snapping its corners cannot turn its facing (`|cross| > 4 sqrt 2 (|b - a| + |c - a|) + 16` in 1/16 GS pixels at 0.5 texels a GS pixel or more), every corner lies within 8000 texels of the target's origin (inside Vulkan's least viewport bounds range, so the GPU rasterizes the triangles from their corners and two triangles sharing an edge share it exactly), and the signed chain of its edges is zero (each triangle counter-clockwise, each edge weighted by its sign, every edge with the same two corners summing to 0); sorts the closed prisms by their least Z into at most 16 groups, each with its range widened by 2^-10 of the depth and 2^-20 so no interpolated depth leaves it; and draws the open prisms as before. Only the triangles' order changes, which the stencil's sum does not see (`INCR_WRAP` and `DECR_WRAP` under one write mask commute). Gates: Z GEQUAL or GREATER, a PSMZ32 depth buffer, a single-sampled pass, a depth target of 0.5 texels a GS pixel or more.

**How much it can take.** The same sixteen pictures with each closed group's dropped region drawn as a probe (a flat draw at the group's least depth, Z GREATER, nothing written, counted by the occlusion query): of the lamps picture's 98,977,197 passing samples 33,662,800 lie where a closed prism's fragments all pass, with one group a prism (32,850,358 with 16 groups a strip, 24,038,358 with one); in three other pictures 33,991,684 of 49,259,464, 15,069,834 of 17,998,054 and 11,413,490 of 12,906,263; in two of the sixteen the volumes passed nowhere (0 samples). The samples that fail the depth test are dropped too and are not counted by that query. What that is worth on the phone is not measured here: the rc bench's row prices it.

The lines:

```
rd: shadow volumes' depth bounds: on (the build's default; self-test passed: the same count over WxH with G bounded groups, T texels shadowed)
rd: shadow volumes' depth bounds: off (the build's default): the device does not offer depthBounds
rd: shadow volumes' depth bounds: first bounded strip, frame F: P prisms, C closed in G groups (reported once)
```

The device's own line says whether the feature is there (`rhi_vk: depth bounds: offered (enabled)` or `not offered`). The start-up self-test (`rd__volume_bounds_selftest`, `RD_CHECK_VOLUME_BOUNDS`) replays a frame of 52 prisms over SCENE's cleared depth (in front of it, behind it, across it, four of them across the whole frame and past its edges, twelve open ones) with the bounds off and on and compares the count read back at its GS size byte for byte; it also asks that the on replay drew bounded groups and the off replay none, and that the count is not empty. `ICO_RD_VOLUME_BOUNDS=0|1|sabotage` is the tests' switch (no setting; sabotage cuts each group's upper bound to its least depth in the self-test, so it must refuse); `ICO_RD_VOLUME_BOUNDS_FAKE=1` runs the plan, its order and its draws with no range set where the device lacks the feature (lavapipe), so the glue is tested there. The rc bench has a variant each way (`the shadow volumes drawn whole (not their closed groups under the depth bounds)`), exact, in the shadows family. Tests: `rd_volume_bounds` (CPU: the closure rules, the plan, and 400 random scenes on a CPU rasterizer with the GPU's rules, drawn as recorded and by the plan with the bounds: the same stencil, fragments left out; sabotaged, some scene differs), `rd_volume_bounds_selftest`, `rd_volume_bounds_sabotage`, `rd_volume_bounds_fake_selftest`, `rd_volume_bounds_fake_sabotage` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)); the volumes' stencil-only entry, the other unit on these draws: [RENDER_POST.md](RENDER_POST.md#the-shadow-volumes-stencil-only-entry).

## The shadow volumes' shared side quads

On in a release candidate behind its start-up self-test (`RD_VOLUME_PAIRS_DEFAULT` in `port/render/rd_volume_pairs.h`: 1 under `ICO_RC_TOOLS`, else 0), off in a release; within a bound, not the same bytes.

**What rasterizes the volumes' samples.** Of the depth bounds' two halves (above) only the fragments' stencil writes are left out; the samples are still rasterized. On the Pixel 4 XL the volumes' draws under a one-pixel scissor cost almost nothing against the same draws whole, so the time is the rasterized fill. `Shadow.c` extrudes one prism a caster triangle, so two caster triangles sharing an edge give two prisms with the same side quad on that edge: the same four corners (the edge and its two extruded ends, bit for bit after the snap to 1/16 GS pixel), one facing out each way, so one in the increments and one in the decrements. Drawn together they change no stencil sample where both pass the depth test or both fail it. Over the sixteen pictures the phone kept as its slowest, replayed at its 3040x1440 setting on lavapipe with each pair's faces drawn again by a probe (nothing written, an occlusion query): on the lamps pictures 690 pairs of 2,184 side quads carry 60.2 % of the volumes' rasterized area (12,393,732 of 20,587,476 GS pixels) and 56.1 % of their passing samples (55,480,587 of 98,977,197); 59.0 % and 54.7 %, and 35.8 % and 13.3 %, on the two other pictures kept at that place; 48.6 % and 46.2 % on one more, and 65 % to 74 % of the area on the rest where the volumes reach the picture (in two pictures they reach none of it). No caps pair up there (25 in two pictures).

**What is left out.** `rd_volume_pairs_plan.c` regroups a strip's triangles into their prisms by `rd_shadow_tris`'s tags, takes triangles 0-1, 3-4 and 6-7 of each prism as its side quads (the strip order 0 1 3 4 5 1 2 0 5 3), keeps a quad as a candidate when its two triangles are in one list, have exactly four distinct corners (x, y and z) between them and share two of them, and every corner lies inside 8000 texels of the target's origin (no clipping); hashes the four sorted corner keys, pairs each candidate with an untaken one of the other list with the same keys, requires the quad strictly convex with the snap's margin (every turn of its outline wider than the depth bounds' thin rule and of one orientation), and moves the kept triangles down in place, each list in its order. The strip is then drawn as its two lists (the depth bounds do not plan it: some of its prisms lack faces). The cut takes 30 us a 1,344-triangle strip on the build host (`rd_volume_pairs`'s timing, the quickest of 200).

**How far it is exact.** Coverage: a strictly convex quad cut along either diagonal covers the same samples once each (Vulkan gives a sample on the shared diagonal to exactly one of its two triangles; each outer edge is drawn by one triangle of each quad with the same end points and the inside on the same side, which a top-left style rule covers alike; Vulkan does not write that rule down, so the self-test checks it). The stencil: `INCR_WRAP` and `DECR_WRAP` under write mask `0x3F` wrap the six counting bits mod 64 and keep the bits above, so nothing saturates and the ops commute. Depth is where it is not exact: the two quads may be cut along different diagonals (in 556 of the lamps picture's 690 pairs they are) and the snapped corners are not coplanar, so the two interpolated depths differ by a sliver inside the quad (zero on its outline, one sign over it); a sample whose stored depth lies in the sliver passed one quad and failed the other, and the drawn count had it one step off where the cut count does not. Counted on lavapipe with each pair's two quads queried apart by the sign of the sliver: 327 samples on the lamps picture (of 98,977,197 stencil writes), 173 and 16 on the two other pictures of that place, 151 and 69 on two more (of 49,259,464 and 17,998,054). Vulkan does not promise the same interpolated depth for the same triangle in another vertex order either.

The lines:

```
rd: shadow volumes' shared side quads: on (a release candidate's default; self-test passed: T of N triangles left out over WxH, the count the same in front and behind, D texels apart across (the bound B), S texels shadowed)
rd: shadow volumes' shared side quads: off (the build's default)
rd: shadow volumes' shared side quads: first strip cut, frame F: P of Q side quads paired, T of N triangles left out (reported once)
window: volume pairs: T of N volume triangles left out (P side-quad pairs in S of A strips)
```

The start-up self-test (`rd__volume_pairs_selftest`, `RD_CHECK_VOLUME_PAIRS`, run again at a new SCENE scale) replays three meshes of 60 caster triangles sharing edges, each extruded into its prisms, over SCENE's cleared depth: one in front of it, one across it, one behind it, with the pairs drawn and left out, and reads the count back at its GS size each time: in front and behind the same bytes; across, at most one texel a GS pixel of the paired quads' longer edges plus two each; pairs left out in the second replay and none in the first; the count not empty. `ICO_RD_VOLUME_PAIRS=0|1|sabotage` is the tests' switch (no setting; sabotage leaves out only the increment of each pair in the self-test, so it must refuse). The rc bench has a variant each way (`the shadow volumes' shared side quads left out (priced: within its bound)`, or `drawn (not left out; priced)`), priced, in the shadows family. Tests: `rd_volume_pairs` (CPU: hand-made pairs, 300 random meshes, the CPU rasterizer: the same stencil where every fragment passes or every one fails, every differing sample in a sliver across; the sabotage differs; the cut's time), `rd_volume_pairs_selftest`, `rd_volume_pairs_sabotage` ([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

## The crack fill at the end

The crack fill above 1x (RENDER_POST.md "Crack filling above 1x") is a full-size pass of its own on SCENE after lists 4-6 in most rooms with fog: SCENE's colour copied, then `crack_fill_ps` reads the copy and SCENE's depth. On the Pixel 4 XL (Adreno 640, 3040x1440) the bench row "the fog's table sprite not drawn (and the crack fill it arms)" saved 4.5 to 6.4 GPU ms a frame and "the fog's table sprite not drawn, the crack fill kept" 0.5 to 2.0, so the fill costs about 3.5 ms where it is drawn. The owner's ruling allows the fill to be retooled in any form that meets the same goal (no visible cracks above 1x, no new artifacts).

What marks a crack: SCENE's depth alone (`crack_test.hlsli` `crack_at`): a texel in a run of at most R texels along its row or column with a texel in front of it at each end, either not covered by any draw (depth 0) or behind both ends by a step in depth. The fill writes colour only, never the depth, and nothing reads a mark it leaves. The depth stays in SCENE to the frame's end, so the same test can be made later; a draw after list 7 that writes the depth is seen as that draw's surface.

The form (`port/render/rd_crack_end.c`, `rd_crack_end.h`): where the present fold (RENDER_POST.md "The present fold") takes the reduction, `blit_fold_ps` is the frame's last read of SCENE (the present's own draw, or DISPLAY drawn on demand for another reader). With `g_blend.w` bit 16 it runs the fill's test at each middle texel on SCENE's depth, bound at `t2`, and reads the crack's nearer end instead of the crack: the same reach, share and early leave (`g_blend.xy`, `g_blend.z`, `g_blend.w` bit 2; no gathers). The fill's own pass, its colour copy and its swap are not made. The open border's strip columns are not tested, so a debt with strips draws the fill as before.

When: the decision is made at the fog, where the fill is armed. The fill is owed at the end when the switch is on, its self-test passed, the present fold is wanted with its self-test passed, and the replay before folded its reduction without strips. At the reduction (`rd__present_scene_skip`) a fold debt without strips takes it; anything else draws the owed fill in its own pass before the reduction, or at the walk's end where no reduction came, each counted by reason. While the fill is owed the store plan keeps SCENE's depth stores to the replay's end, as for the effects depth.

What changes in the picture: a crack takes its neighbour's colour as the frame ends instead of as lists 4-6 left it. Where a later draw (the glow's add, the aura's paste, list 11's 2D) fell differently on the crack and on its neighbour, the crack now shows the neighbour's finished texel, and the glow's and the aura's reads of SCENE see the cracks unfilled. The fill drawn after all (a debt it cannot ride) is drawn at the reduction, so it shows the same picture as the fill at the end.

Gate: the start-up self-test (once, before a replay, from `rd__present_fold_due`) fills a synthetic 96x64 SCENE (a random colour; a depth of a near surface in blocks, a farther one with a small slope and uncovered texels, the early leave's own test input) at the reaches 1x1, 2x2, 3x2 and 3x3 three ways: `crack_fill_ps` with every texel written (today's fill), and `blit_fold_ps` with the fill at the end and the identity tint, by the full path and by the early leave. Both must equal today's fill byte for byte, and today's fill must have changed some texel. A difference turns the fill at the end off for the session. `ICO_RD_CRACK_END=sabotage` gives its arms a reach of 0, which must refuse.

Switch: `ICO_RD_CRACK_END=0|1|sabotage` (tests and the bench only, no config key): on in a release candidate (`ICO_RC_TOOLS`), off in a release. The rc bench's rows in the effects family under the fog and the reduction: "the crack fill at the frame's end, in the present fold's read of SCENE (its own pass not drawn; priced: the cracks' colour)" (the fold forced on with it) and "the crack fill at its place after lists 4-6 (not at the end; priced: the cracks' colour)". The variant line's cuts end `crack end N` (`RdPerfRecord.crackEnd`), beside `crack fills N`.

Lines:

```
rd: crack fill at the end: on (the release candidate's default): where the present fold takes the reduction, ...
rd: crack fill at the end: self-test passed (96x64 texels at reaches 1x1, 2x2, 3x2 and 3x3, N texels filled: ...)
rd: crack fill at the end: off for this session: the self-test refused: <the first differing texel>
rd: crack fill at the end: the owed fill drawn in its own pass after all: <why> (the first 8, then every 100th: N so far)
rd: crack fill at the end: N of M replays with a fill took it in the present fold's read of SCENE; first refusal: <why> (self-test passed)   (10 s, beside the present fold's line)
<dump>: stats: crack end on (self-test passed): the last replay took it; N of M replays with a fill took it   (rd_replay_tool --stats)
```

Tests: `rd_crack_end_ab` and `rd_crack_end_sabotage` (TESTING_PROGRAMS_RENDER_2.md). The A/B replays the present fold's fixtures today's way, with the fill at the end and with no fill. `tools/crack_end_ab.py` counts the pixels today's fill changed that the fill at the end left unfilled, which must be 0. It also reports the pixels more than 2 levels from today's picture with their box and a 4 x 4 grid of where they fall.

## The shadow composites over their live cells

On DATE's snapshot path a shadow's three composites into SCENE are sprites over the volumes'
rectangles, and on the Pixel 4 XL they cost 4.9 to 5.7 GPU ms a frame in the halls and stage 40
frames measured, a cost that follows the fragments drawn (9.3 to 13.1 million), of which 81 to 97 %
fail the composite's alpha test (the level's taps read alpha 0 there). Here each rectangle's draw of
a composite is one instanced draw of a grid of cells, 32x16 over the rectangle
(port/render/rd_shadow_cells.c, port/shaders/shadow_cells.hlsl `shadow_cells_vs`, no vertex
buffer, one instance a cell). A cell's corners are the sprite's own vertex at those GS places: the
position and depth as the sprite's vertex shader takes them, its one colour, the UV the sprite's
corners' UV taken in proportion to the place. The vertex shader reads the level itself (no mask:
the level is already bound for the composite's fragment entry, and the texture layout gives that
slot to the vertex stage as well as the fragment stage; the shadow levels are made with
`RHI_TEX_VERTEX_READ`, so on Vulkan their barriers into and out of the sampled state wait for the
vertex shader stage too, for those textures alone, and a composite whose texture is not such a
level is drawn as before): a cell's window is the bilinear
taps of the UVs at its edges, one texel wider each side, clamped on a clamped axis and each texel
wrapped as the sampler's REPEAT wraps it on a repeating one (the game's composites and the
self-test's frame sample their level with REPEAT on both axes; a repeating window as wide as its
axis is taken live); where no texel of the window has
alpha above 0 the cell's six corners are put at one point and nothing of it is rasterised. A window
wider than 48 texels on an axis is taken live unread. The fragment entry, blend, DATE read and the
rectangle's scissor are the composite's own; there is no scissor per cell and no stencil.

A collapsed cell writes the same nothing as today: every tap of every pixel reads alpha 0, the
filtered alpha is 0, As is 0 after MODULATE, the composite's GREATER 0 test discards and AFAIL KEEP
writes nothing. The map from place to UV is affine, so every pixel centre of a cell lies between
its edges' UVs; the margin of one texel covers the interpolation's rounding (the CPU test moves each
UV by up to half a texel). The cells share their edges (integer edges in GS units, the same
function for both sides of an edge), so no pixel is drawn twice or missed.

Not exact by construction. A live cell's UV is interpolated from the cell's corners, not from the
sprite's, and both hardware rasterisers and lavapipe round an interpolated value per triangle, so a
bilinear tap's weight can round otherwise than today's on some pixels. It is therefore a reversible
item under the owner's rule for switchable items (on in release candidates, off in a release,
priced on the phone and listed for his ruling), not an exact cut. The start-up self-test on the
device draws the shadow tiles' synthetic frame (its second variant, whose shadow lies where the
composite's DATE test passes, so today's composite writes pixels) four ways: today's draw, over the
cells, without the composites, and over the cells by a constant colour (`reduce_row_const_ps`, no blend, depth or DATE, nothing drawn after
them), SCENE read back after each. The constant colour's pixels are the GPU's own live cells, so a
cell with no covered pixel centre is a collapsed one, counted on the CPU. The verdict on SCENE's
bytes: equal, exact on this device; no byte more than 1 level apart and no pixel that today's draw
changed outside the live cells (a collapsed cell's), on in a release candidate with the counts
logged; otherwise off for the run, the first differing pixel logged. A pixel today's composites
write (today's draw against the replay without them) that no live cell covers fails it. It is also
not run (off) where today's composites change no pixel, no composite was drawn over its cells (each
reason said with its count), the cover could not be drawn, or no cell collapsed or none lived. The sabotage twin inverts each cell's verdict, so the live cells collapse and the
self-test must refuse.

Where it is taken: a boxed composite on the snapshot path that the snap tiles do not take, its run
one sprite of six vertices (an axis-aligned box with a UV per corner, one Z and colour) in one
pass, the composites' straight-line case (DATE GREATER), either wrap, single-sampled, with
dual-source blending, the twin's module and pipeline made. The twins of the composites' keys are in
the start-up set where it is asked. Everything else is drawn as before, each reason logged once
with its first case: not six staged sprite vertices, the two-pass fallback, the MSAA epoch, not the
composites' case (the DrawCB's words said), not one box with a UV per corner, the twin's pipeline
not made, or a noted composite whose command opened no run of its own. A run stays open past the
next composite's note (two composites sharing one DATE set-up), so every noted composite is kept
until its run is met.

How it is switched: on in release candidates (`RD_SHADOW_CELLS_DEFAULT`, `ICO_RC_TOOLS`) behind the
self-test, off in a release until the owner rules, off after a lost start (the loss ladder); no
config key; `ICO_RD_SHADOW_CELLS=0|1|sabotage` for tests. The rc bench prices it in the shadows
family ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-shadow-composites-over-their-live-cells)):
on, off, and on at a 16x8 grid, each forced whatever the self-test's verdict (a row is a
measurement; its picture check is the safety) and each counting the composites of the form it
drew its way, so only a row that met no composite of the form is flagged.

The lines:

```
shadow cells: asked, held until its start-up self-test passes (...): each shadow composite's rectangle drawn as a grid of 32x16 cells, ...; on where its self-test finds SCENE's bytes within 1 level and no pixel changed outside the live cells   (once, at start)
shadow cells: on (self-test passed, exact on this device: SCENE the same bytes over N texels, C composites over M cells, K of them collapsed (the cover's count))
shadow cells: on (self-test passed, not exact (on in a release candidate): D bytes differ over N texels, the largest by 1 level, the first pixel X Y; none outside the live cells; ...)
shadow cells: off for the run (self-test failed: D bytes differ, the largest by L levels (more than 1), the first pixel X Y)
shadow cells: C composites over their cells (R draws, M cells issued: cells issued, not collapsed, the vertex shader's verdict is not read back here; the start-up self-test counts the collapsed ones), K drawn as before   (10 s)
shadow cells: off for the run (self-test not run: no composite was drawn over its cells: N <reason> (<its first case>), ...)
shadow cells: a composite drawn as before: <reason> (<its first case>; command C, frame F; reported once for this reason)
<dump>: stats: shadow cells on: C composites over cells (R draws, M cells), K as before: N <reason> (<its first case>), ...   (rd_replay_tool --stats)
```

Tests: `rd_shadow_cells`, `rd_shadow_cells_selftest`, `rd_shadow_cells_sabotage`,
`rd_shadow_cells_ab` and `rd_shadow_cells_ab_sabotage`
([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)). The A/B replays one shadow fixture at
1920x1440 (the Pixel 4 XL's rows) with the cells off and on and holds every target within 1 level.

Measured on lavapipe (the hall's worst frame of the Pixel 4 XL's bench set, at the phone's setting
with the Adreno profile faked): the self-test passed exact (SCENE the same bytes over 4380480
texels, 207631 of them written by the composites, 752 of the 1024 cells collapsed by the cover's
count); the frame's three composites all drawn over their cells (15 draws, 7680 cells), the
picture the same bytes as with the cells off; the three bench rows each turned the frame's
composites. The cover's count is an upper bound: with every cell forced live it still found 32 of
1024 cells without a covered pixel centre (cells the rectangles' scissors cut to nothing). No
phone figures yet.

## The reduction's texel function in float

The reduction's sprite (SCENE into DISPLAY) was drawn by entries that read the texel and apply
g, the fades fold's steps then MODULATE with the tint, in uint arithmetic (sprite_reduce_ps,
sprite_comp_ps, the straight-line entries `sprite_straight_tex_ps` and
`sprite_straight_tex_fades_ps`). On the Pixel 4 XL (Adreno 640, lamps frames, the rc bench's
reduction rows, each row proven applied) the whole picture moved by -3.8 to -4.4 ms with the draw
under a one-pixel scissor, -3.4 ms by the present's plain copy, -3.3 to -3.8 ms by Load, and -1.3 to
-2.7 ms (GPU -2.7 ms) by `reduce_row_float_ps`, the same bytes in float, whose picture check passed.

So wherever the nearest window is on (one SCENE texel a DISPLAY texel at a whole offset,
port/render/rd_present_scene.c), a dual-source key of the reduction's form whose DrawCB is the
TEX or TEX_FADES case is drawn by port/shaders/reduce_float.hlsl (port/render/rd_reduce_float.c):
the texel by Load at the pixel plus the offset (the DrawCB's param.xy), g in float alone
(reduce_float.hlsli): `reduce_float_tex_ps` (MODULATE), `reduce_float_fades_ps` (the steps, then
MODULATE), and where the CPU sees the identity, `reduce_float_copy_ps`, the texel itself. The
identity is the TEX case (MODULATE with TCC, an RGBA32 texel, no alpha test, no fold step) with the
tint 0x80 on every channel of both of the sprite's vertices: (t 128) >> 7 is t and min(t, 255) is t.
The fades case has one step at least and never takes the copy. The turn is at the bind, after
every other entry's turn, inside the reduction's window (rd_reduce_hw.c rd__reduce_hw_window),
matched by the key noted at the DrawCB and the replay.

Exact on 8-bit values: a step cd + ((cs - cd) k + r) >> 7 is cd + floor((cs k + r - cd k) / 128)
in float; every product is below 2^24 (cs, cd at most 255, k at most 0x80, the CPU's gate in
rd_fades_fold.c), the shift of a signed value by 7 is the floor of its quotient by 128, and the
product by 1/128 is exact. k at most 0x80 keeps each step's result in 0..255. MODULATE is
min(floor(t c / 128), 255), t c below 2^16. A step applies by a factor 0 or 1 from step() on the
count, its bars-only bit and the texel's row against the bars' rows (gs_fold_applies).

Proof on the host: `rd_reduce_float_test` mirrors the float statements in C float against
gs_math.hlsli: one step for every cs, cd, k 0..128 and both roundings, MODULATE for every texel and
tint, the factors against gs_fold_applies, 2^20 drawn chains with the edges; the sabotage twin
(the floor made a rounding) must differ. Proof on the device: a start-up self-test
(RD_CHECK_REDUCE_FLOAT) draws a ramp (each channel every value 0..255 along every row) by
`sprite_ps` at one texel a pixel by nearest and by the float bodies through the note and the turn,
in six bands (the tint 0x80 by the copy, two other tints, three fades fold forms with the rounding
or the floor, bars-only steps, edge words) at 3040x1440 (offset (1, 0)) and 2x (offset (1, 1)),
every byte compared; a mismatch keeps today's entry and logs the first differing texel. Off on a
device without dual-source blending and for a start after the loss ladder's rung. Tests-only
`ICO_RD_REDUCE_FLOAT=0|1|sabotage`.

Lines: `reduce float: the reduction's draw at one SCENE texel a pixel in float (...): on (the
build's default; self-test passed: ...)`; once a body `reduce float: the reduction's draw by
reduce_float_fades_ps (case 13, Load at the pixel plus the whole offset (1, 0)), frame N (reported
once a body)`; once a reason `reduce float: the reduction's draw kept today's entry: <why>, frame N
(reported once a reason)`.

## The present fold in float

The present fold ([RENDER_POST.md](RENDER_POST.md#the-present-fold): the reduction's pass on
DISPLAY not begun, the present drawing DISPLAY's texels from SCENE) was a net loss on the Pixel 4
XL while its read of SCENE carried the reduction's uint arithmetic (`blit_fold_ps`:
`blit_scene_g`'s steps and texture function), and its default is off in every build. The
reduction's own draw in float ([above](#the-reductions-texel-function-in-float)) then gained 2.3
to 3.4 ms a picture in every scene on the same phone (its device self-test passed). So the
fold's read has the same float body: `blit_fold_float_ps` (port/shaders/blit_straight.hlsl
BS_ENTRY 8, port/render/rd_fold_float.c) is `blit_fold_ps` statement for statement (the texel
under the pixel, the strips at their U, the crack fill at the end, the colour adjustment) with g
as reduce_float.hlsli has it: `rf_bytes` of the sample, `rf_fold` (the steps, bars-only steps by
the bars' rows against SCENE row q.y), `rf_modulate` by the tint. Exact on 8-bit values for the
reasons given above. Taken where the fold's g is MODULATE with TCC (DECAL and TCC RGB keep
`blit_fold_ps`), for the present's own draw, DISPLAY drawn on demand and the fold's self-test's
way B alike (rd_present_scene.c `rd__present_scene_fs`).

**The bars.** The fold refused a frame whose fades fold had bars-only steps (the letterbox), as
`blit_scene_ps` does. It takes them now: the bars' SCENE rows go in the fold's `g_mode.z` (the
strips hold `g_aux1.z`, the turns `g_aux1.w`), and both bodies apply a bars-only step where
gs_fold_applies says at SCENE row q.y. The reduction's sprite under the fold reads that same row:
the fold is taken only in the nearest window (one SCENE texel a DISPLAY texel, a whole offset),
where sprite_fold's row r0 is the texel's own row, and the fades fold refuses bars where the
reduction resamples over several rows (above 1x). The strips sample at the row's centre with a
vertical weight of 0, so their row is q.y too. The present fold's self-test has a third run with
the second step on the bars (rows inside SCENE). The flicker watch's read of SCENE
(`flick_tiles_ps`) takes no bars: a frame folded with bars is a gap in the watch.

**Gate.** A start-up self-test run with the reduction's float self-test (RD_CHECK_REDUCE_FLOAT):
a ramp SCENE (each channel every value 0..255 along every row) presented one texel a pixel by
`blit_fold_ps` and by `blit_fold_float_ps` with the same DrawCB, six bands (the tint 0x80, two
other tints, one with the colour adjustment, three fades fold forms with the rounding or the floor,
bars-only steps, edge words, the bars' rows inside each band), the strips on both sides at a U
between two texels, at 3040x1440 (offset (1, 0)) and 2x (offset (1, 1)), every byte compared. A
mismatch keeps `blit_fold_ps` and logs the first differing texel. Tests-only
`ICO_RD_FOLD_FLOAT=0|1|sabotage` (sabotage: the float arm's red tint one level up, which the
self-test must refuse).

**Rows.** The fold stays off by default; the rc bench prices it (effects family, each row
counting `rowReplaced`, so a row that changes nothing is flagged): `the present fold on with g in
float` (the presents `blit_fold_float_ps` drew), `the present fold on with g in uint` (the
presents `blit_fold_ps` drew), `the present fold off` (the reductions the fold would have taken).

**Proof on lavapipe**, the phone-matched replay of at-45-9908 (the dump of a phone frame with a
fades fold of three steps with the letterbox's bars-only step, which the fold refused before:
`--enhanced --present 3040x1440 --full-height --full-pixel --game-selftests --stats --repeat 3`,
the Adreno 640's fake device and pass env): the fold's float self-test passed (5295104 texels the
same as `blit_fold_ps`), the present fold's own self-test passed with its third run (13132800
pixels the same, DISPLAY and SCENE 3042x1440, offset (1, 0)), the fold took 1 of 1 presents by
`blit_fold_float_ps` (286 draws and 18 passes against 288 and 20 with the fold off), and the
presented picture is the same bytes as the fold off (the float reduction in its own pass; both
PNGs SHA-256 5f8354f44bbd2f64...). The bench over the same frame (effects rows, one timed replay a
row): every variant ran (57 of 57), the picture check compared 139 pictures with 0 differing, and
each of the three fold rows replaced 1 draw in 1 of 1 timed replays (the two on rows one pass, one
draw and 16.7 MB stored fewer than their baselines). Lavapipe's milliseconds are not a price; the
phone's rows are. With `ICO_RD_FOLD_FLOAT=sabotage` the float self-test refused at
its first texel (band 0, the float arm's 81 against `blit_fold_ps`'s 80), `blit_fold_ps` drew the
fold with the bars, and the picture was again the fold off's bytes.

Lines: `fold float: the present fold's read of SCENE with g in float (blit_fold_float_ps, where
its g is MODULATE with TCC): on (the build's default; self-test passed: ...)`; `fold float:
self-test: N texels the same as blit_fold_ps at the Pixel 4 XL's 3040x1440 (offset (1, 0)) and 2x
(offset (1, 1)), ...: the same bytes`; on a mismatch `fold float: self-test failed at texel (X, Y)
of case C (WxH, band B): the float body's RRGGBBAA, blit_fold_ps's RRGGBBAA: blit_fold_ps draws
the fold`; once a body `fold float: the present fold drawn by blit_fold_float_ps (g in float),
frame N (reported once a body)`.

## The glow's paste over its live cells

In a lamps picture (the glow's LAMPS plan, [RENDER_POST.md](RENDER_POST.md#the-glow-where-it-adds-light))
the glow ends by adding WORK3 (408 x 128 on the Pixel 4 XL) over the whole of SCENE. On the lamps'
worst frame (lavapipe, 3042 x 1440) that paste shades 4.38 million fragments and changes 3.35 % of
SCENE's pixels: WORK3 is (0, 0, 0, 0) outside the lamps' blur, so the rest add nothing. Before the
chain, the glow's clean-up (staticBlur.c cleanUpFB) draws two sprites of SCENE's alpha alone, the
mask's input, rasterising 8.76 million fragments; the LAMPS plan does not draw the mask. Two cuts
take these, each exact, each behind its own start-up self-test, and both may be on together.

The paste over its live cells (port/render/rd_glow_cells.c, port/shaders/glow_cells.hlsl
`glow_cells_vs`). The paste's inside (the part its inside entry draws under its scissor,
`fx_paste_lean_ps` or `fx_paste_straight_ps`) is one instanced draw of a 96x48 grid of cells over a
GS rectangle that holds the scissor, no vertex buffer, one instance a cell. The vertex shader reads
WORK3 itself: a cell's window is the first texel of the bilinear taps at its two corners, one texel
wider each side, clamped; where every byte of every texel in the window is 0, and the cell holds no
lamp texel (the lamps' boxes the CPU knows, up to three, the last the union of the rest), the cell's
six corners are put at one point and nothing of it is rasterised. A window wider than 48 texels on
an axis is taken live unread. The edge rows outside the inside are drawn whole, as before.

Why it is exact. Both inside entries take U and V from the pixel's position (`SV_Position`, the
statements of post_lean.hlsl `pln_uv`), not from an interpolant, so a live cell's fragments are the
whole draw's. In a collapsed cell every tap reads (0, 0, 0, 0): the paste would add 0 to RGB and
write alpha 0. SCENE's alpha there is already 0, but where the clean-up's second sprite marked the
background 192, which on the lamps' frames is the lamps' own texels (measured equal on the worst
frame); the lamps' cells are kept live, so the paste writes that alpha too. The start-up self-test
proves the bytes on each device: the paste of a source of WORK3's shape (0 but for a block of 4 x 4
random texels) onto random RGB over the clean-up's alpha (0, and 192 over a lamp box away from the
block), the inside whole against over its cells, every byte compared, for each inside entry in
force, at the Pixel 4 XL's scale and under Full pixel's crop; and once more over the cells onto
alpha 255, whose pixels still 255 are the GPU's collapsed cells. It passes where the bytes are equal
and the cover found a collapsed and a live pixel; anything else turns it off for the run with the
first differing pixel logged. The sabotage twin tests each cell half the grid away, so the self-test
must refuse.

The clean-up left out (port/render/rd_glow_cleanup.c). The glow's frame scan (rd_glow_light.c)
notes the sprites before the band that write SCENE's alpha alone: untextured, no Z write, no DATE,
the colour mask's A alone or a blend that keeps RGB for every Cd and Ad, no alpha test that writes Z
on a fail. A read of SCENE before the band (a texture of SCENE, DATE, a blend on Ad, a copy, a
command the scan does not know) forgets the sprites before it. From the band to the paste any read
of SCENE but the mask, which the plan does not draw, keeps them drawn, and so does a paste that does
not rewrite SCENE's alpha whole (its colour mask's A, no FBMSK on it, no DATE, no blend on Ad, an
alpha test that cannot fail or fails to FB_ONLY, no Z test, the whole scissor and target). In a
LAMPS picture with neither, the sprites are not drawn. Exact: nothing reads the alpha they write
before the paste writes it again; the crack fill keeps SCENE's alpha as it is (its RGB does not read
it) and is placed from the recorded commands, so it does not move; after the paste the LAMPS plan
holds only where nothing reads SCENE before a draw rewrites its alpha whole. With the paste over its
cells, a collapsed cell keeps lists 0-3's alpha instead of 0: SCENE's RGB is the same and that alpha
is the one nothing reads. Its self-test draws the paste onto the clean-up's alpha and onto lists
0-3's random alpha (the same RGB), each inside entry whole, and over its cells where those passed:
RGB compared everywhere, the alpha wherever the paste writes it. The sabotage twin leaves the paste
out of the second arm, so the self-test must refuse; in a frame it leaves the clean-up out whatever
the plan.

How they are switched: each on in release candidates (`RD_GLOW_CELLS_DEFAULT`,
`RD_GLOW_CLEANUP_DEFAULT`, `ICO_RC_TOOLS`) behind its self-test, off in a release until the owner
rules, off after a lost start (the loss ladder); no config key; `ICO_RD_GLOW_CELLS=0|1|sabotage` and
`ICO_RD_GLOW_CLEANUP_SKIP=0|1|sabotage` for tests. The cells' twins of the inside entries' keys are
in the start-up set where asked. The rc bench prices each in the effects family
([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-glows-paste-over-its-live-cells-and-the-clean-up-left-out)):
on and off, each counting what it turned so a row that changed nothing is flagged.

The lines:

```
glow cells: asked, held until its start-up self-test passes (...): the glow's paste's inside drawn as a grid of 96x48 cells in a lamps picture, ...   (once, at start)
glow cells: on (self-test passed, exact on this device: SCENE the same bytes over N texels, M cells issued, D inside pixels in collapsed cells and L in live ones (the cover's count), E inside entries at 3.75x3.214 and cropped 9 a side)
glow cells: off for the run (self-test failed: SCENE differs at pixel X Y of case C by ENTRY: got for want): the paste's inside drawn whole
glow cells: the first paste's inside over its cells (command C, frame F, 96x48 cells over WxH at X,Y, B lamp boxes); reported once
glow cells: N pastes' insides over their cells (M cells issued: issued, not collapsed, the vertex shader's verdict is not read back here), K drawn whole   (10 s)
glow clean-up skip: on (self-test passed: SCENE's RGB the same bytes over N texels with and without the clean-up's alpha, the alpha the same wherever the paste writes it (K texels of collapsed cells keep theirs, read by nothing), E entries, whole and over the cells)
glow clean-up skip: the first picture without its clean-up (frame F, 2 sprites, commands A to B); reported once
glow clean-up skip: the clean-up drawn: SCENE read between the clean-up and the paste, or the paste not rewriting its alpha: WHY (frame F; reported once for this reason)
glow clean-up skip: N sprites not drawn in P pictures, K pictures drew their clean-up   (10 s)
<dump>: stats: glow cells on: N pastes over cells (M cells), K whole (off a, test b, plan c, form d, pipe e)   (rd_replay_tool --stats)
<dump>: stats: glow clean-up skip on: N sprites not drawn in P pictures, K drawn (off a, test b, plan c, read d)   (rd_replay_tool --stats)
```

Tests: `rd_glow_cells_ab` and `rd_glow_cells_sabotage`
([TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)).

Measured on lavapipe (the lamps' worst frame at the Pixel 4 XL's matched setting, the phone's
3040 x 1440 with Full height and Full pixel): both self-tests passed (the cells': the same bytes over
1,088,640 texels, 1,026,696 inside pixels in collapsed cells and 54,464 in live ones, two inside
entries; the clean-up's: RGB the same over 2,177,280 texels, whole and over the cells); the paste's
inside was drawn over 4,608 cells and the clean-up's two sprites were not drawn; the presented
picture is the same bytes with each cut alone, with both, and with neither; with both words
`sabotage` both self-tests refused and the picture is the same. No phone time yet: the rc bench rows
price them.

## The additive sheets within 2 levels left out

A reversible item (switchable, on in release candidates behind its start-up self-test, off in a
release, priced on the phone). On stage 42's boat picture lists 4-6 hold 37 sheets that rasterise
45.2 million fragments at 3042 x 1440 on lavapipe, about 12 layers a pixel; most are drawn as Cs FIX
+ Cd (mode 0) at FIX 4 to 86 of 128, and on lavapipe 2.03 million of their fragments change no byte
and a further 5.45 million change none by more than 2 levels (per draw, not summed).

What it does (port/render/rd_sheet_add.c, rd_sheet_add_check.c). A list 4-6 MESH on SCENE drawn as
Cs FIX + Cd (ABE, no PABE, no DATE, no PRIM.AA1, COLCLAMP 1) that writes no depth (Z write off, or
an alpha test that fails at every pixel by the alpha plan's range of As with AFAIL FB_ONLY or
RGB_ONLY) and whose SCENE alpha is written again before anything reads it (rd_alpha_drop.c's rule
over the replay's commands, the scan rd_zero_cut.c uses) adds to each colour channel a term the
blender rounds from x = Cs FIX / 128 levels. The plan bounds Cs per draw on the CPU: the texture's
largest R, G or B over every texel (a plain RGBA32 image, no GS levels, no pack replacement; every
filter weights texels by non-negative weights and generated levels are averages), the prelit
stream's largest vertex colour as vu_prelit_vertex converts it (plus one where the vertices differ,
for the interpolation's rounding), MODULATE's min((T C) >> 7, 255). The draw's bound b is
(Cs FIX + 64) >> 7 where the self-test measured the blend to round a term to nearest, else the
ceiling (Cs FIX + 127) >> 7. Draws are left out smallest bound first while, at every cell of a 64 x
64 grid of 64 GS pixels the draw's screen box touches, the bounds already left out there plus b
stay at most 2; b = 0 draws are left out whatever the budget. A pixel's change is at most the sum of
the bounds of the left-out draws whose box holds it, and each such box touches the pixel's cell, so
the cell's sum bounds it. The box is the mesh's stream bound through the payload's matrix
(rd__vis_gs_bounds); a box not known counts on every cell; at the draw the box is worked out again
from the matrix it is drawn with and must lie in the planned cells. Leaving a sheet out only
removes light: later adds and subtracts carry a difference as it is (the blend rounds the same for
an integer Cd), a lerp shrinks it, COLCLAMP cuts it. Premises not proven: that the device rounds a
term the same way at every Cs and FIX as at the self-test's three probes, and that its rounding of
Cd + x does not depend on Cd.

The self-test (RD_CHECK_SHEET_ADD): SCENE cleared; in list 5 band meshes at FIX 1 over grey 8 x 8
textures at vertex colour 128: three probes (terms 63, 191 and 255 of 128) whose increments give the
rounding kind, then one black sheet (bound 0) and six of grey 160 (a term of 1.25 levels each: bound 1 to nearest, 2 by the ceiling) over one band;
cleanUpFB's alpha sprite in list 7. Drawn without, with and without again: passed where the two
without agree, every byte with the unit is within 2 levels of without, and sheets were left out
(one exact). ICO_RD_SHEET_ADD=sabotage raises the budget to 255, all six grey sheets go and the band
is six levels darker: refused. Lines: `rd: sheet add: ...: on (self-test passed: N of 10 sheets
left out (E exact), D of B bytes differ by up to L levels (the bound 2); the blend's term rounded to
nearest (the probes added 0, 1 and 1 levels for 63, 191 and 255 of 128), in T ms)`; 10 s `window:
sheet add: P pictures left out N additive sheets (E exact, B by a bound), the largest summed bound
at a cell L of 2 levels, the term rounded to nearest (measured) | drawn: why n, ...`; `--stats`
`stats: sheet add: ...` and `stats: sheet add plan: ord:out bB ord:bB ord:why W ...` (the last
plan's candidates). The rc bench rows "lists 4-6's additive sheets ... left out: on" and "...: off
(drawn)" in the scene family each count the draws they turned (rowReplaced).

Measured (lavapipe, the boat's worst picture worst-42-4436 at the Pixel 4 XL's 3040 x 1440
setting, the unit held behind its self-test against ICO_RD_SHEET_ADD=0, the same repeat count): the
self-test passed (lavapipe's probes added 0, 1 and 1 levels: a blender that rounds the term down,
which the nearest rule's bound holds; 6 of 10 sheets left out, up to 1 level). Of the 40 list 5 commands 40 were candidates: 9 drawn for their
GS levels (the window fog), 2 for a vertex colour not bounded here (the boat's ripples are not a
prelit stream), 29 past the budget, 1 left out: the ninth fog sheet (FIX 8, bound 2, 2,915,543
fragments rasterised on lavapipe by the per-draw count of the boat frame's ledger, matched by order).
The presented picture: largest difference 2 levels, 1,291,813 of 4,377,600 pixels differ (none by
more than 2). The other fog sheets' bounds are 2 to 19 levels and the clouds' 52 against measured
changes of at most 2 for several of them: the bound by the texture's largest texel and the draw's
largest vertex colour is far above what the sheets add at most pixels, so the budget is spent on
one draw. A bound per triangle (each triangle's own vertex colours over its own cells) is the next
form; not built. No phone time yet.

The bound per triangle, counted (rd_replay_tool --sheet-tris 3042x1440 --no-device, CPU only,
port/render/tools/rd_replay_sheettri.c; its fragment counts agree with lavapipe's per-draw counts
within 4 %, 43.56 million against 45.21 million on the boat): each triangle's own vertex colours,
the texels inside its UV box at every GS level (so the window fog is a candidate too), the same
2-level rule over the triangles' cells. Fragments left out, the unit's per-draw choice in brackets:
boat worst-42-4436 2.68 million by the boxes' cells, 2.81 million by the covered cells (2.81), of
which 2.28 million exact (the clouds' dark triangles); at-42-4443 2.35 million (0); stage 40's
worst-40-11867 16.71 million (16.69, nearly all exact). Each fog sheet is 8 large triangles of one
bright texture at one vertex colour, so its triangles' bounds are the sheet's (4 to 19 levels). The
boat's ripples, the only candidates that are not prelit, are 8,312 fragments. So the per-triangle
form is not built.

Where the waste is: depth. SCENE's depth from lists 0-3 drawn on the CPU (the same tool) puts 11.2
million of the boat's sheet fragments in sheets every fragment of which fails GEQUAL and 13.0
million in triangles that wholly fail (at-42-4443 11.0 and 13.0, stage 40 13.7 and 17.2). The three
cloud sheets (10.85 million on the CPU, 10.83 million on lavapipe, merged into one draw) lie at GS Z
74,119 to 213,653; the least depth under them is 1,118,472, written by list 0's stage mesh
st24a_p2_demo (commands 0:640, 0:706, 0:715: opaque prelit draws of code 32, one mesh under the
same matrix rows). Lists 1-4 write no depth over them (the sheets and the fog sprites have Z write
off), so the depth at list 5 is list 0's.

Why the culler cannot say it today (port/render/rd_vis.c, rd_vis_hiz.c): it tests only list 0's
mesh and grid draws (hizDraw); its record is reset at every copy (hizCommand), which the fog's
depth read is; an occluder draw whose screen box is under a 64th of the frame is refused and only
triangles that large count (hizCollect), and a cell counts as covered only when one triangle
covers it whole (rd__vis_hiz_raster), so a mesh of many medium triangles covers almost nothing; and
on a tile-based GPU the occlusion test is off by default (rd_vis.c modeOf: it cost 6.8 ms of the
Mali-G52's CPU a replay), so on the phone it would not run. Counted with the culler's margin: the
cloud fragments inside one draw's interior (every texel within 2 GS pixels written by the same
draw) are 86 % but no cloud triangle is wholly inside one; inside one group's interior (the draws of
one mesh under the same rows) 96 % of the cloud fragments and 77 of the 101 cloud triangles on
screen (8.40 million fragments), never a whole cloud draw. Hidden triangles inside one group's
interior: 9.86 million on the boat, 9.16 million at-42-4443, 3.31 million on stage 40.

The design (exact, not built: it needs the per-triangle draw the bound did not justify, and a CPU
cost to price on the phone). A unit of its own beside the sheets' plan: (1) occluders: list 0-3
prelit or lit mesh draws writing SCENE's depth under GEQUAL, their triangles from
rd__vis_hiz_mesh_ex with no area floor (exact corners within r, as today); (2) groups: draws of one
mesh with the same matrix rows and clip mode; an edge whose two corners another triangle of the
group has bitwise the same is inside, any other is a boundary; (3) a cell of 2 x 2 GS pixels is
covered when the group's triangles wind round its centre (no face culling: a winding number other
than 0 means some triangle of the group holds the point) and no boundary edge comes within the
culler's grown cell plus er and HIZ_SHRINK of it: the GPU's fill rule gives every sample on a shared
edge to one of its two triangles, so the snapped group leaves no hole away from its boundary; the
cell's bound is the least corner Z of the group's triangles touching it, less 1; (4) the record
holds from list 0 to the sheet while nothing lowers SCENE's depth (judged by the drawn state: a
clear or a copy into SCENE's depth, a Z write under a test other than GEQUAL or GREATER resets it;
copies out of it do not); (5) occludee: each sheet triangle's box and largest Z, hidden when every
cell under the box holds a bound above Zmax plus the culler's margin; the hidden triangles left out
of the draw's index list, the merged cloud draw split where a triangle is kept. On the boat that
would leave out about 8.4 million cloud fragments; the CPU cost (projecting the stage mesh's 15,740
vertices a picture) is the open price.
