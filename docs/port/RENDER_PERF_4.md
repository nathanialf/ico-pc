# Render performance, part 4

The sequel of [RENDER_PERF_3.md](RENDER_PERF_3.md), which reached the file cap.

## The VU pre-pass's passes

**Why.** The Pixel 4 XL's passes-in-order table for the lamps scene (the window's 10 s line in a
release candidate's log, `tools/phone_report.py passes`) listed 13 pieces named "VU pre-pass" on targets
"record 1024xN" (N from 7 to 141), 0.07 to 1.87 ms each, 7.56 ms summed, all before list 0. Read
as 13 passes a picture that would have been the largest piece of the picture not yet priced.

**What the 13 pieces are.** Two passes a picture, not 13. The pre-pass (`port/render/
rd_replay_vu.c` `vuPrepassRun`) runs once a replay, before list 0: every mesh, grid and particle
command the native draw does not take is evaluated once into the frame slot's record buffer, in
pass V (a point draw a batch of entries: their vertices, then the sprites) and pass T (the
triangle stages over pass V's records; T reads V's slots, so a barrier sits between them). Each
pass is a timing piece of 1024 x the rows it fills (`rd__perf_pass(..., RD_PERF_ID_RECORD,
ICO_VU_REC_W, usedV)` and `usedT`). The table told pieces apart by their size, so each picture's
row counts made a piece of their own: the line's own words say "in 17 of 33", "in 9 of 33", ...
and the 13 pieces' replay counts add to 66, two a replay over the block's 33 timed replays.
Weighted by the replays each was in, the 13 pieces are 0.81 ms a picture, which is the 0.8 ms the
same log's `window: compare:` line gives for "pre-pass" in that scene (the logo picture 0.2 ms;
its vertex invocations 11 k a picture in the lamps scene, 2.8 k in the logo).

What bounds the count: two passes a replay always (pass T only where a triangle slot is used).
What they load, clear and store: nothing. On the Pixel the record is written by the vertex
shaders' stores (the log: "the record stored by the vertex shaders into the frame slot's record
buffer: no render targets, no copies"; "the store passes begin without an attachment"), so each
pass is a render pass without an attachment (`recStorePassOpen`): the table's bytes for them are
0.0 loaded, stored and cleared. The record is one buffer for both passes (pass V's slots from row
0, pass T's from row `rowsV`), so the requested atlas already exists: one target, row ranges.
Who reads it: the draws of the commands left in the pre-pass, through `vu_main_vs`, which reads
its corners from the record at t4 (`vu_common.hlsli` `vu_rec_buf`, a `StructuredBuffer<uint4>`):
a storage buffer read, not a texture sample, so the phone's vertex-stage texture price does not
apply to it.

**What the pre-pass records on the Pixel.** The same log's native draw line (cumulative over the
run; its "a replay" figures at the lamps scene): about 26 entries and 9,300 vertices a replay;
the reasons the native draw did not take them: prelit 12 entries, 5,700 vertices "region" (code 32
without the proof that every vertex is inside the region window: the region test is a triangle's,
it needs the three corners, which pass T gives and a vertex shader does not have), and skinned 13
entries, 3,700 vertices "skin": every skinned command is kept in the pre-pass while the VU skin
check is on (`rd_replay_vu.c`: `c->type == RDC_SKINNED && rd__vu_skin_check_on() ?
RD_NATIVE_NO_SKIN`), because the check picks its command at the draw (at most one every 100 ms,
`rd_vu_skin_check.c` `rd__vu_skin_pick`); the check is on by itself on an Adreno with a window
(issue 163's device table row), so on the Pixel every skinned command of every picture is drawn by
`vu_main_vs` from the record rather than by the native draw. That is most of the 33 `vu_main_vs`
draws of list 0 on the lamps frame. The tool's replay of the lamps frame (no window, so the check
off) records 1 entry of 838 vertices (the region refusal) in its two passes.

**The cuts asked for, checked.**
- (a) every record in one pass on one target: there is one target (the record buffer) and two
  passes, held apart by pass T's read of pass V; nothing to merge on this path.
- (b) records kept across pictures: a record's words are its corners after the program's
  transform (GS positions, colours, the triangle stages' verdicts), so a record is the same only
  where its matrices, constants, frame and mesh are; under a moving camera or the between-ticks
  blend of the presents (every picture at 60 against the game's 30) the matrices change every
  picture. Counted with the content key (below).
- (c) no clear and no load: none today (no attachment on the stores; under the targets the planes
  are DONT_CARE already, `vuRecPassBegin`).
- (d) a tiny record folded into its consumer: that is the pre-pass off for the command (its draw
  evaluates the program in its own vertex shader, `vu_X_vs`, up to 52,286 SPIR-V words against
  `vu_main_vs`'s 7,133), priced by the off row.

**The rows** (`port/render/rd_vu_pp_rows.c`, `rd_vu_pp_rows.h`; rc bench, the scene family; select
them with `ROWS=VU_pre-pass`, offered first where ROWS names them; `rd_replay_tool` holds one for
the run with the tests' word `ICO_RD_PP_ROW=off|on|twice|compute|stores|skin`; each counts in the
bench's `replaced` what it turned):
- `the VU pre-pass off: every VU draw evaluates its corners in its own vertex shader (the
  record's two passes not drawn)`: the bracket's floor (counts the frame's VU commands);
- `the VU pre-pass on: its record's two passes ahead of the lists (the run's own)`: its pair;
- `the VU pre-pass recorded twice: its two passes drawn once more, the same words (what the
  passes cost)`: the passes' price (two passes more, the same picture);
- `the VU pre-pass's record written by compute dispatches (no render pass) where the vertex
  shaders store it` (and `..._stores` the reverse where compute writes it): the two passes
  become dispatches outside any render pass;
- `the VU pre-pass without the skin check's hold: the skinned commands drawn by the native draw
  where the check does not pick them (priced)`: offered where the skin check is on; a command the
  check then picks is refused by the native draw at its draw and drawn by its program's entry.

No earlier phone price: no bench csv of `build-host` phone runs names the pre-pass; the nearest is
`the native draw off (the reference path; held to the native gate)` (everything back in the
pre-pass), on the three lamps frames -1.47, +2.33 and +0.10 ms, the boat frames +3.3 to +6.0 ms.

**Lavapipe A/B** (the phone-matched setting of [RENDER_PERF_3.md](RENDER_PERF_3.md#experiments-priced-by-rows): `cmp` of the PNGs, and for the
skin row `tools/png_level_diff.py`; the skin pair with `ICO_RD_VU_SKIN_CHECK=1`, the check on as
on the Pixel):

| frame | passes (base / off / twice / compute) | off, twice, compute against base | skin row against the check on | skinned left in the pre-pass (check on / skin row) |
|---|---|---|---|---|
| lamps 1-1151 | 23 / 21 / 25 / 21 | same bytes, each | 0 pixels differ | 1 entry 668 vertices / none |
| lamps 1-952 | 23 / 21 / 25 / 21 | same bytes, each | 0 pixels differ | 2 entries 740 vertices / none |
| lamps 1-1196 | 23 / 21 / 25 / 21 | same bytes, each | 0 pixels differ | 1 entry 612 vertices / none |
| boat 42-4436 | 21 / 19 / 23 / 19 | same bytes, each | 0 pixels differ | 2 entries 677 vertices / none |
| hall 43-6148 | 21 / 19 / 23 / 19 | same bytes, each | 0 pixels differ | 2 entries 677 vertices / none |
| stage 40 40-11867 | 22 / 20 / 24 / 20 | same bytes, each | 0 pixels differ | 1 entry 432 vertices / none |

The tool's bench on the lamps frame (`ROWS=VU_pre-pass`, the check on): every row ran 1 of 1,
pictures compared 4, differing 0 for the exact rows; replaced 89 (the frame's VU commands) for
off, on, twice and compute, 27 for the skin row (lavapipe times say nothing of the phone).

**What is on by default.** Nothing changed: the record by compute dispatches is exact on six
frames but unpriced (on the Pixel the stores were taken at start for a reason of their own: the
stores are the device's first rung); the skin row is exact on six frames but changes how the skin
check's picked command is drawn (its program's entry, not the record); both wait for the phone's
price and the owner. The keys of consecutive pictures (`ICO_RD_PP_KEYS`,
`docs/port/evidence/perf/pp_keys.py`; the key over every command the pre-pass walks): the boat's
frames 4436 and 4443 (7 game frames apart) share 0 of 207, the hall's 6148 and 6185 0 of 369, the
lamps' 1151 and 1196 0 of 78; the lamps frame against itself in another run 89 of 89 (the key is
stable). A record kept across pictures finds nothing to keep on these frames: cut (b) not built.

**What is left.** The region refusal (code 32 commands whose vertices are not all proved inside
the region window: about 12 entries and 5,700 vertices a replay on the Pixel's lamps scene) is the
pre-pass's lasting work; a native form of it needs a triangle's three corners in one shader (the
record's pass T is that form). Every frame here records two passes; the phone's price of the off,
twice, compute and skin rows says whether either of the remaining choices pays.
