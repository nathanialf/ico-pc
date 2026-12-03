> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# ROOT179 hand-back: what makes the Mali-G52's GPU job die with the index compaction on

No repo file changed, nothing committed, the game not run, no cmake/ninja/ctest in the int build dir. Work files under scratch/v01117/ROOT179/ (listed at the end). "R:n" = v01117/evidence/179/report/ico-pc.log line n. "L6p" = v0117/evidence/179/report/ico-pc-previous.log (v0.11.6, the 5 min run). Reporter files read as data only.

## Verdict: NOT FOUND

The mechanism inside the G52's driver or hardware is not proven. Four of the six brief candidates are dead by proof, and the other two cannot explain v0.11.6. What remains is narrowed to the shape of the compacted index lists. Two properties are possible (S1, S2 below). Both appear only with the compaction. Neither appears in any frame that ran clean on the phone. Both are in replay 28 and in every real frame of this phone. No evidence from the phone separates them, and no CPU-computed number can: the missing fact is a GPU behaviour.

## How it was tested

- **The phone's start-up order on lavapipe.** I relinked rd_vuprepass_selftest_test with an instrumented copy of rd_vu_audit.c. The copy logs each draw, each planned call, each entry and each list read back after the fence. The run used the phone's switches: Arm fakes, `ICO_RD_VU_COMPACT_ARM=1`, compute record, `NO_DUAL`, `NO_DYNAMIC`. It ran the same sequence as R:201-221: the compaction's own test, then the zero-area cull's, then the twins'.
  - All of them passed.
  - The same sequence under synchronisation validation with the submit-time checks gave 0 validation messages (run/err1.txt).
  - In the twins' test, lavapipe replays 33/34/35/36 correspond to the phone's 27/28/29/30. The evidence: 7 meshes and 42 index values; 7 draws in okA and 6 in okB (the eye and front cases share a pipeline without the twins and merge); 5 draws without the plain case. This confirms I179's reading that replay 28 is okA.
- **The phone's own frames.** I relinked rd_replay_tool the same way and replayed fx-mali-loss, fx-mali-loss-before (v0.11.6's loss dumps), fx-mali-frame, fx-mali-17008 and fx-mali-slow541. I replayed each with the G52 form on (`ICO_RD_VU_COMPACT=1 ICO_RD_VU_COMPACT_ARM=form`, `--aspect 21:9`) and again with it off.

## Per candidate

### (f) A size or count limit hit by large index values: KILLED

- The premise is wrong. "the lists from value 1048576" (R:203) is the lists' place in the fourth plane: the draw's firstIndex (rd_vu_compact.c:716-723). It is not an index value.
- The values are raised from 0, one call's range after another (rd_vu_compact.c:47-63).
- The own test drew 0..131035, with a span of 131036 vertices: 20.5 MB at 164 B a vertex. It passed.
- Replay 28's seven draws hold values 0..104, each spanning 15 vertices, 105 for the whole pass.
- Real frames with the form on: list 0 spans sum to 16.5-51.2 MB (the audit's "worst pass" lines). Those spans equal the uncompacted ones, which run clean.

### (a) The driver's range comes from the list, and the filler lies outside it: KILLED for v0.11.16

- The filler is corner 1's own value plus the draw's raise (vu_tri.hlsl:706-718).
- The CPU writes src+raise for every value before any draw is recorded (rd_vu_compact.c:105-110, 746-789; called at rd_replay_vu.c:3183, inside the pre-pass).
- So every value pass K leaves is one the CPU wrote in that triangle. Any range taken from the list, by anyone, at any time, holds every index fetched.
- Read back on lavapipe, the twins' frame:

  | draw | CPU range | values after pass K |
  | --- | --- | --- |
  | 0 | 0..14 | inside |
  | 1 | 15..29 | inside |
  | 2 | 30..44 | inside |
  | 3 (eye) | 45..59 | 46 46 46 58 58 58 |
  | 4 (front) | 60..74 | 61 61 61 73 73 73 |
  | 5 | 75..89 | inside |
  | 6 | 90..104 | inside |

- In the real frames, 0 of every compacted draw read back lies outside its CPU range.
- (a) can still explain v0.11.6, where the GPU wrote the whole list after recording.

### (b) Missing or wrong synchronisation: KILLED

- The compute bracket's close is a global barrier: SHADER_WRITE at COMPUTE, to INDEX_READ, VERTEX_ATTRIBUTE_READ, SHADER_READ and TRANSFER at VERTEX_INPUT, VERTEX, FRAGMENT, COMPUTE and TRANSFER (vk_cmd.c:2863-2874, 1020-1029, 1187-1195). It is flushed before the counts copy and before SCENE.
- Under the G52 form, an index read made too early would see the CPU's whole list anyway.
- R:220-221 ("first scope 0x400, second 0x1000, 1 image barrier") is SCENE's read-back transition. The zero cull's test has the same lines (R:212-213).

### (c) The CPU writing the lists while the GPU still reads them: KILLED

- The slot's fence is waited before s_slot is chosen (rd_replay.c:5758-5768). The record is per slot, like the ring.
- v0.11.6 wrote nothing from the CPU and still failed.

### (d) The zero-area cull together with the compaction: KILLED as the cause

- On lavapipe, the cull's own compacted replays (31/32: one plane draw of 66 values) ran with both on. On the phone they left no stall line (the first is R:222).
- v0.11.6 had no zero-area cull (no such line in its log).

### (e) The twins: KILLED as the cause

- They passed and drew in v0.11.15 (L15:231).
- v0.11.6 had no twins.

### Brief items checked against the code

- (1) holds: the own test passed.
- (2) holds: the GPU stopped inside SCENE. Stamps are BOTTOM_OF_PIPE (vk_cmd.c:3090), so the pre-pass and pass K finished.
- (3) and (4) are kept as above.

## What separates the frames that died from those that ran clean

| frame | compacted draws a pass | smallest value | all-filler draw |
| --- | --- | --- | --- |
| own test (phone: passed) | **1** (the merge joins the 4 copies: one draw of 96768 values a replay; R:203's "4 draws" are the planned calls) | 0 | no |
| zero cull test (passed) | 1 (66 values) | 0 (CPU) / 1 (after K) | no |
| v0.11.6 record test (passed) | 1 (120 values) | 0 | no fillers |
| replay 28, okA (died) | 7 | 0, 15, 30, 45, 60, 75, 90 | 2 (eye, front) |
| real frames, form on | 154-1274 | 75 % not a multiple of 4 (fx-mali-17008: 955 of 1274) | 40-85 % (590 of 1274) |
| real frames, off (v0.11.7-15) | — | 0 of 10500 draws not a multiple of 4 | none |

- **S1.** A draw's smallest index value is not a multiple of 4.
  - Uncompacted values are kick·4+corner (shader_consts.h:597), and runs keep draw 0 unraised (rd_replay_vu.c:910-925), so their smallest value is always 4k.
  - Arm documents that Mali shades indices in groups of 4, rounded down to a multiple of 4 (index-group thread below), and that this shades indices the draw does not reference on hardware before Immortalis-G925 (sub-allocation thread below).
  - Arm also documents that Bifrost allocates vertex memory for each draw's min-to-max range (memory-limits doc and repack thread below).
  - So a driver that starts that allocation at an unaligned minimum would store up to 3 vertices below it. That is inference, not documented.
  - The open driver sets offset_start = min_index and sizes its buffers by max-min+1 with no rounding (Mesa pan_cmdstream.c, PAN_ARCH<=7). That is the open driver's choice, not Arm's.
- **S2.** Every triangle of a draw is a filler (i,i,i). No Arm behaviour links this to a fault.
- **More than one compacted draw in a pass.** This is not visible to the hardware beyond S1/S2, so it is not credible as a separate cause.
- **Not explained by S1 or S2.** In L6p, 164 of 709 dead pictures stopped before list 0's start. They come in two long stretches; my grep counts 147 + 17. Either the trigger also hits the pre-pass (pass K or its copy) in some scenes, or this driver's stamps are only ordered per job chain. That cannot be checked from here.

I checked our own shader's reads for the extra indices each group of 4 shades. They stay in bounds: vertices from base to base+count, slots from A-1 to B. The one exception is a misaligned draw whose entry has base 0 and whose garbage slot word carries LATER. That case is not in replay 28.

## Where the earlier analyses were wrong

- **TRI-COMPACT rank 1 (~45 %) and the brief's (a)** cannot produce v0.11.16's fault. COMPACT2's form defeats them, and the device still died. The form fixed, at most, v0.11.6's other cause.
- **COMPACT2's own test and R:203** certify a shape that play almost never draws. Of 308-2850 compacted draws in a real frame, only 2-3 have a smallest value of 0. The test never drew two compacted draws in one pass, a misaligned draw, or an all-filler draw.
- **I179** was right not to blame the twins outright. Its "inside SCENE" and "cannot separate" findings now stand narrowed as above.

## A correct compaction, if S1 is the cause (not built)

- Round each planned call's first raised value up to a multiple of 4.
- Use corner 0 as the filler instead of corner 1.
- Then every compacted draw has today's mod-4 pattern exactly.
- S2 cannot be avoided by a list of the same length.

## Start-up check that would have caught S1 on the CPU

- Before any GPU work, check that every planned call has (lo+raise) % 4 == 0. v0.11.16 fails it at the second call of every frame.
- The test frame must also contain two or more unmerged compacted draws in one pass and at least one all-filler draw.

## The fact that needs a device

Does r32p1 on Bifrost fault on S1 or on S2? No CPU-computed log line from the reporter can answer that. The cheapest safe way is a Bifrost phone in the project's hands running the twins' frame in three arms: aligned raises with corner-0 fillers; no all-filler case; one case per pass. The other way is to ask Arm (developer@arm.com, as Peter Harris suggests in the repack thread below).

## Sources

All quotes from Arm staff are by Peter Harris, Arm employee. The other material is either the open Mesa driver or the Khronos samples, as marked.

- Khronos Vulkan-Samples docs/memory_limits.adoc (about Arm's driver): https://github.com/KhronosGroup/Vulkan-Samples/blob/main/docs/memory_limits.adoc
- Large index differences fail on G71/G76; "Indices are always shaded in groups of 4 sequential index values": https://community.arm.com/support-forums/f/graphics-gaming-and-vr-forum/52444/drawcall-will-fail-on-mali-gpu-when-there-is-large-index-value-diff-in-index-buffer
- "Index groups always round down to a naturally aligned base index": https://community.arm.com/support-forums/f/graphics-gaming-and-vr-forum/55793/about-mali-gpu-index-buffer-processing-group-of-4-indices
- Out-of-range SSBO crash from overshaded vertices; "fixed to only shade referenced index ranges in the Immortalis-G925": https://community.arm.com/support-forums/f/mobile-graphics-and-gaming-forum/57608/using-suballocation-for-vertex-buffer-causes-gpu-crash-on-mali-gpu
- G76 VK_DEVICE_LOST from large ranges; "the min/max range used for memory allocation is determined on a per-draw basis"; developer@arm.com offered for offline help: https://community.arm.com/support-forums/f/graphics-gaming-and-vr-forum/49770/do-we-need-to-repack-our-vertex-buffers-for-mali-g76-to-avoid-vk_device_lost
- Mesa pan_cmdstream.c, the open driver: https://fuchsia.googlesource.com/third_party/mesa/+/refs/heads/main/src/gallium/drivers/panfrost/pan_cmdstream.c

## Work files (scratch/v01117/ROOT179/)

- `src/rd_vu_audit_x.c`: the instrumented audit (log lines start "X179").
- `bin_selftest_x`: linked against snap/, which is the int build at 02:13, the v0.11.16 renderer.
- `bin_replay_x`: linked against snap2/, the int build at 02:32, which already includes FIX179. Its draw path is unchanged.
- `run/`:
  - `err1.txt`: the validation run.
  - `err3.txt`: the record test in the old form.
  - `err4.txt`: the phone's start-up sequence.
  - `rp_*.err`: the fixtures with the form on.
  - `off_*.err`: the fixtures with it off.
- `py/props.py`: the shape tally.
- `dl/`: the downloaded Mesa and validation-layer sources.
