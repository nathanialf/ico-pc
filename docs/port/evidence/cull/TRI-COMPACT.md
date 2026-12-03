> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# TRI-COMPACT: why the index compaction blacked out the Mali-G52 (issue 179), read-only

Read-only. Nothing was built or run, and no repo file was edited. The only file written is this one.
No new attachment was downloaded: all v0.11.6-period attachments are already under
scratch/v0117/evidence/179/ (report, loss, startup-activity). `gh issue view 179` confirms
that list (comment of 2026-11-14T12:03:52Z).

Shorthand for the logs:

- L6 = scratch/v0117/evidence/179/report/ico-pc.log (v0.11.6, short run)
- L6p = .../report/ico-pc-previous.log (v0.11.6, the 5 min run)
- L7 = scratch/v0118/evidence/179/unz/ico-pc.log (v0.11.7)
- L15 = scratch/v01116/evidence/179/unz/ico-pc.log (v0.11.15, today's)

Code is int/v01116 (W10, cc5750e37) unless the v0.11.6 tag is named.

## 0. The premise, checked against L15 (it is partly wrong)

**The triangle counts are for all lists, not list 0.**

- "64-91k triangles in list 0" is the whole picture's VU index count (fused scissor pairs counted
  twice; CULLMEASURE.md:63). Examples: `window: VU: 688 draws, 64k triangles` (L15:1409) and
  `1712 draws, 76k` (L15:1686).
- List 0 in the boat (stage 42, 24a4demo) is 39k, 24k, 31k and 49k triangles
  (`boxes against triangles: list 0 ...`, L15:1393/1479/1569/1670).
- Those blocks' list 0 times are 58.4, 20.3, 64.7 and 61.2 ms (`before list 0 + list 0`).

**542 ns is not a tiler/binning cost.**

- RD_RC_TRIANGLE = (small-triangle frame − large-triangle frame) / 2046 triangles
  (rd_ratecard_run.c:782).
- It therefore contains each small triangle's 3 vu_main_vs invocations (3 × 118.29 ns = 355 ns,
  L15:339), plus set-up, binning and the 2x2-quad waste. The quad factor is 21.85x (L15:341).
- Inference: only about 190 ns a triangle is left for set-up, binning and quad waste.

**Triangle count does not predict list 0's time in the boat.**

- 24k triangles take 20.3 ms (L15:1474 block) and 39k take 58.4 ms (L15:1388 block). The extra
  15k triangles cost about 2.5 µs each, about 5x the card's figure.
- The three slow boat blocks have 42-45 stalls in 37-40 replays, most in list 0 (L15:1399, 1575,
  1676). Their median GPU work is 49.5-58.5 ms, worst 234-256 ms.
- The fast block has 3 stalls.
- Inference: the 7-13 fps boat is driven by list 0 stalls/outliers at least as much as by
  per-triangle cost.
- At 542 ns, list 0's triangles account for 13-27 ms of 20-65 ms.

**The compaction does not take triangles away from the tiler.**

- Drop and outside triangles are already rejected before binning: "culled triangles never enter
  the tile lists" (docs/port/evidence/cull/CULLMEASURE.md "What the classes cost").
- The compaction keeps the list length. It writes each such triangle as a degenerate filler (corner
  1 three times: vu_tri.hlsl:544-551 in the v0.11.6 text, now vu_tri_keep_cs :706-709).
- So it saves about 2 of 3 vertex invocations a left-out triangle. It does not save binning.

## 1. What the reporter saw, what the v0.11.6 log says, what v0.11.7 changed

**Reporter** (issue 179, 2026-11-14T12:03:52Z): "Since the latest update, the game is completely
black—including cutscenes, menus, and gameplay—and the on-screen controls flicker constantly."
They attached a report zip, a loss zip and startup-activity.txt.

**The v0.11.6 log** (L6; L6p is the same):

- **Device:**
  - `barriers: wide (a tile-based phone GPU, Arm...)` (L6:28)
  - `no dualSrcBlend` (L6:34)
  - `robust access off (the default...)` (L6:40). v0.11.5 on this phone ran with robust on via an
    old `[dev] gpu_robust = true` (MALI179.md "Premise added": v0116 log lines 9, 15, 41, 73).
  - dynamic state none (L6:41, 60)
- **Compaction:**
  - To be tried (L6:69), then `on: passed its start-up self-test` (L6:158).
  - Self-test text: "the index compaction (a copy past the target's edge) ... byte for byte over 4
    replays in both frame slots, 60 vertices and 4 sprites in 8 pre-pass draws (2 passes, 110
    triangle slots)" (L6:159).
  - The self-test ran on a **16-row record** (`16384 slots (16 rows, 1024 KB a frame slot)`,
    L6:123).
  - Play's record was then **made anew at 512 rows**, 32768 KB a slot, after the self-test (L6:192-193).
    So play's fourth plane is memory the self-test never touched.
- **The failure:**
  - From the first 3D picture (replay 149, frame 124): "16 of 19 recorded stamps came back
    unwritten after its work was signalled finished (the first: list 0's end; the last written:
    list 0's start)" (L6:460).
  - That is a job fault, not a hang. The fence signals, list 0 and everything after it are
    dropped, and the 2D/menus are lost with it. That explains "menus" black too.
  - MALI179.md counts 70/709 such lines and 8/1200 clock restarts.
- **Compute finished:**
  - The keep stage's counts were read back throughout: `3739 of 23066 in list 0 (16.2 %) ... the
    other lists 7792 of 13660 (57.0 %) (127 pictures read back)` (L6:607; also L6:711; L6p:606,
    710, 820, 918).
- **No validation-like lines.** The `rhi_vk: barriers:` lines are informational kinds and counts
  (L6:101-156).
- **Index span at the loss:**
  - `the widest 14314 ... 0 indexed VU draws past 2^24 - 1 of 1614` (L6:790).
- **Device loss:**
  - Only at backgrounding: `device lost` at vkDeviceWaitIdle (L6:749-755), then `the graphics
    device was lost; quitting` (L6:789).
  - Not during the black play itself.

**v0.11.7:**

- Commits:
  - 98ca35faf sets `RD_VU_COMPACT_ARM_DEFAULT 0`.
  - MALI179 round 2 (4a0aee5c3) removed the guard and kept the compaction off by class, a
    report-only "pictures unfinished" line, the background-loss count (e587e088f), and a stronger
    self-test used only where the compaction is tried (the PowerVR class).
- Yes, it was just "off by class". The flags-off decision is the owner's (memory
  ico-pc-v0117-decisions.md:68).
- Robust access stayed off in v0.11.7 (L7:50, :86). The compaction is off (L7:82). The reporter
  says play is steady (issue-179-v0118.md draft, first line).
- **Fact that follows:** robust-off alone does not black out the phone. With v0.11.6's other
  attempts still on, the compaction is the trigger. Compaction on with robust on was never tried.

## 2. Ways the compaction can black out this device and not lavapipe, ranked

### Constraint all candidates must meet: the v0.11.6 self-test passed

- Its pictures were byte-equal in all 4 replays, including the first replay in each frame slot.
- At v0.11.6, `rd__vu_compact_active()` is false during the pipeline-gather replays (`!g_rdWin.first`,
  `git show v0.11.6:port/render/rd_vu_compact.c:381-382`; the gather sets the window,
  rd_vuprepass_selftest.c v0.11.6 ~:673-681).
- So the first replay in each slot drew from a fourth plane the GPU had written in the same
  picture, over never-written memory.
- **A GPU that reads the list before pass K's writes are visible would have drawn garbage or
  nothing there, and the self-test would have failed. It did not.**
- So at small scale the lists the draws consumed were right (inference).

### Rank 1 (most likely, about 45 %): the driver derives each indexed draw's vertex range from the index list's contents before pass K writes them (a CPU or early scan)

**Why this kind of draw needs a range.** Bifrost (G52) job-manager hardware needs a min/max vertex
range for every indexed draw. It sizes the varying and position allocation from it: Khronos
Vulkan-Samples docs/memory_limits.adoc, 180 MB region, as cited in
ico-pc-v0117-decisions.md:57. Mesa's panvk for job-manager GPUs computes it per indexed draw today
with a GPU helper `panlib_draw_index_minmax_search_helper` before the draw
(src/panfrost/vulkan/jm/panvk_vX_cmd_draw.c, fetched from the fuchsia Mesa mirror this session).
Older panfrost/panvk did it on the CPU with a min/max cache (pan_minmax_cache.c). A driver that
scans on the CPU at record or submit time sees what the fourth plane held before this picture's
pass K. ARMSX2 PR 934 describes a G52 driver that reads indices back on the CPU (weak source,
memory note).

**For:**

- v0.11.6 is the first release whose index lists are GPU-written. Every other list is CPU-written
  into the ring or mesh arena, and those always worked.
- The fault is in list 0's render-pass job (L6:460), while compute completed (L6:607).
- Every picture faulted from the first one, on a 512-row record made fresh after the self-test
  (L6:192).
- Under this hypothesis, stale contents at plane positions that shift every picture give wrong
  ranges. The raised values are cumulative up to 277k-401k (ROOT179.md round 1). A stale window
  containing a fresh zero gives a range of 0..top_k: tens of MB a draw at 164 B a vertex, past the
  180 MB region within a few draws.
- Lavapipe has no such range, so it cannot show this.
- ROOT179's audit proved the true spans equal the off arm's (rd_vu_audit round 2). That fits this
  hypothesis: the true lists are fine, and the range the driver used was not.

**Against or unknown:**

- Arm's own driver is closed and not documented here. Conformance would require it to handle
  GPU-written index buffers. A CPU scan at record time would be a driver bug. A GPU scan placed
  before our compute→index barrier is also possible, and is the same failure class.
- The self-test's first-use replays read never-written plane memory. If the driver scanned zeros
  there, a range [0,0] for ~110 slots must have been tolerated at that size (heap slack). That is
  unverified.
- In steady play, stale layouts are close to current ones. Why every picture kept faulting rather
  than some is inferred from per-picture layout shifts, not shown.

### Rank 2 (about 20 %): the draws read stale list contents on the GPU at play scale (visibility or sync), turned into a fault by robust access off

**Mechanism.** One buffer is written by compute (pass K) and read as INDEX by the draws. The keep
stage also reads `vu_rec_buf` as the same SSBO (vu_common.hlsli:2089-2090). The barrier is
documented as complete: the compute bracket's second scope has VERTEX_INPUT + INDEX_READ, with
"wide" barriers on tile-based phones (ROOT179.md table "Sync", vk_cmd.c:868-875, 2711-2721;
L6:28). A stale value with the current raise subtracted (merge builds) or not gives a record slot
far outside the draw's range. With robust off, that is an unbounded storage read, which is a job
fault on Mali (issue 95's class, vk_device.c comment per MALI179.md).

**For:**

- This explains why v0.11.5 with robust on would not have shown it, and why lavapipe (bounds-checked
  reads, ROOT179.md B) does not.

**Against:**

- The self-test's first-use replays would have drawn wrong pictures if the GPU read unwritten
  lists (above). They were byte-equal.
- No barrier defect was found in the code audit.

### Rank 3 (about 10 %): the Mali compiler turns the one-lane SSBO stores into 16-byte read-modify-writes

**Mechanism.** `vu_rec_out[q].x = v` (vu_tri.hlsl:574-592, `vu_keep_store`). Neighbouring
invocations write neighbouring lanes of one uint4. o = y + 3t, so invocations t and t+1 share
texels.

**Consequence.** A widened RMW loses writes. The draw then gets a previous picture's value or zero,
and with robust off that is an out-of-range record read.

**For:**

- This fits "lavapipe fine" and "scale-dependent" (lost writes need concurrency across waves).

**Against:**

- SPIR-V has a component access chain, so this would be a driver compiler bug.
- At 60 vertices a lost write in replay 1 (zero memory) should have changed the picture.
- **Testable on the device** by reading back the plane (rd_vu_audit's list check, ROOT179.md
  "Lists").

### Rank 4 (about 10 %): robust access off as a co-factor of 1-3, or of an access the audit missed

**For:**

- Compaction on with robust on was never run on the phone.
- v0.11.5 = compaction off, robust on: fine.
- v0.11.7 = compaction off, robust off: fine (L7:50, :82).

**Against:**

- The bounds audit found 0 violations over 6 Mali dumps × 3 arms (ico-pc-v0117-decisions.md:50).

### Rank 5 (under 5 % each): ruled out or nearly, by evidence

- **Index type and width:** 32-bit (ROOT179.md C).
- **Offset alignment:** 3·P·16 = 24 MiB, 4-aligned. minStorageBufferOffsetAlignment does not apply:
  the record binds at offset 0.
- **INDEX usage:** set.
- **Restart value:** never written (cap 0xFFFFFFFE).
- **maxDrawIndexedIndexValue:** 2^32-1 (L6:17; L7:294 "index values up to 4294967295").
- **No draw past 2^24-1** (L6:790).
- **maxComputeWorkGroupCount:** at most about 1000 groups, against at least 65535.
- **maxStorageBufferRange:** binding 32 MiB against v0.11.5's 48 MiB, which worked. The G52's limit
  is 128 MiB from memory and is not in the logs. There is a latent gap: t4/u6 is not clamped
  (ROOT179.md A).
- **Empty compacted list with a zero count:** impossible. `rd_vu_cmp_plan_call` refuses an empty
  list (rd_vu_compact.h:118-124), and counts are CPU-known.
- **Merge raise subtraction:** pure arithmetic, verified on lavapipe and by the audit's list and draw
  checks (0 violations).
- **180 MB region from the true spans:** ruled out. Spans are identical to off (ROOT179.md round 2;
  rd_vu_audit's 1 % rule).
- **groupshared atomics in vu_tri_keep_cs (:684-720):** they only feed the counts texel. The counts
  read back plausible (16 %/57 %, L6:607).
- **Indirect draw count read before compute:** none. There are no indirect draws ("no indirect
  draw", rd_vu_compact.h:22).
- **Fourth plane overlapping planes 0-2:** offsets are disjoint by construction (ROOT179.md A).

### Rank 6: the self-test's coverage (this is certainly a defect, whatever the mechanism)

The v0.11.6 test:

- used a 16-row record that play discarded (L6:123 vs 192);
- used tiny draws (60 vertices, 110 slots);
- used an identical plan layout every replay, so after a slot's first use stale contents = current
  contents;
- did not check stamps.

So a driver that consumes pre-compute contents (rank 1), or a GPU that reads stale lists (rank 2/3)
past the first use, could pass.

## 3. What a self-test must draw to catch it, and today's test

**It must:**

- (a) run on the record play will use: play's rows, made before the test and kept (MALI179 added
  this);
- (b) use draws of play size: several draws of 4-16k triangles, with spans in the thousands, so a
  wrong range overflows the varying region instead of hiding in heap slack;
- (c) make the plane's prior contents differ from the lists each replay writes:
  - shift the plan layout every replay (a pad call of k·N indices first, so every `at` and raise
    moves);
  - include one replay over never-written memory;
  - include one replay over poisoned memory (vkCmdFillBuffer of value 0 in an earlier, fenced
    submission; index 0 is in range, so a wrong read draws wrong pixels rather than faulting);
- (d) fail on unwritten stamps or clock restarts (MALI179 added this) and on any picture difference;
- (e) read back the fourth plane after pass K and check it against the CPU's expectation
  (rd_vu_audit's list rule). This separates wrong lists (rank 3) from right lists drawn wrong
  (rank 1/2).

**Today's rd_vuprepass_selftest.c:**

- It has:
  - (a): `rd__vu_compact_selftest_far` plus a presized record, :654-673;
  - (d): rd_health stamps, :660, :772-786;
  - frames moved per replay: ST_SHIFT_X/ST_SHIFT_CAM, :137-140, :223-273.
- It does not have:
  - (b): the same small meshes, buildStream/makeMesh :223-260;
  - (c): the plan layout is identical every replay. Moving vertices changes positions, not `at` or
    raise. The only first-use replays are on the plane's middle;
  - (e).
- It does not run on the Mali-G52 at all: with ARM default 0 "no keep-stage pipeline ... nothing in
  the self-test" (MALI179.md section 1).

## 4. Proposal

### A fix that holds under ranks 1, 2 and 3 (none of them proven): a CPU-written superset list, with the GPU writing only fillers

- Before recording a planned draw, the CPU writes that draw's source list + raise into the fourth
  plane. Its slot's previous GPU use has already been fenced: the frame slot's fence is waited
  before reuse.
- Pass K then overwrites only the left-out triangles with the filler (i1 + raise, inside
  [lo, hi] + raise).
- What each failure would then draw:
  - **Rank 1:** a driver scanning contents before pass K sees the full list. Its range is a
    superset of every value the GPU later writes, so the range is correct.
  - **Ranks 2/3:** a stale or lost write leaves today's uncompacted triangle. That is a correct
    picture, only uncompacted.
- **Needs:**
  - the plane in host-visible memory: on Mali every memory type is host-visible, and RD_MEM_DEVICE
    is used today (rd_replay_vu.c:257-258);
  - about 12 B a list-0 triangle copied a picture: about 0.3-0.6 MB in the boat, from L15's list 0
    24-49k triangles (inference).
- The keep stage keeps its decisions. Only kept triangles' stores go away (fewer stores).
- I would still gate it behind the stronger self-test below.

### If the owner wants the cause first: one self-test with the arms below, run once at start-up on the G52 (each logs one line; the compaction stays off for play unless the arm that matches the shipped path passes)

1. **E0:** today's form (identical layout). Expected: passes, reproducing v0.11.6.
2. **E1:** play-size draws, the layout shifted every replay, one first-use and one poison-0 replay;
   pictures plus stamps.
   - E1 fails ⇒ the device consumes pre-compute contents (rank 1, 2 or 3).
   - E1 passes ⇒ the cause is play-only (scale or content not reproduced): report that.
3. **E2:** E1 plus a plane readback checked on the CPU.
   - Lists wrong ⇒ rank 3 (compiler stores).
   - Lists right but picture or stamps wrong ⇒ rank 1 or 2.
4. **E3:** E1 with pass K in its own submission, which the CPU waits for before submitting the draws.
   The draws' command list is recorded before that wait.
   - Passes ⇒ the scan happens at submit, or the problem is GPU visibility (rank 2).
   - Fails ⇒ the contents are read at record time (rank 1, CPU scan).
5. **E4:** E1 through vkCmdDrawIndexedIndirect, with the CPU-known count written by the CPU. The
   driver must then compute the range itself on the GPU.
   - Passes while E1 fails ⇒ rank 1. Indirect would also be a second fix candidate (cost on
     Bifrost unknown).
6. **E5:** E1 with the superset fix above. It must pass for the fix to ship on this class.

**Safety:**

- Everything runs before play into the self-test's own targets. Every failure refuses the
  compaction for the run (the existing `rd__vu_compact_refuse` path), so no wrong picture reaches
  play.
- Risk: a job fault in the self-test could escalate to a device loss on this driver. v0.11.6
  faulted for minutes without a loss until backgrounding (L6:460-755), so that is unlikely, but it
  is not excluded. The loss ladder's next start would then turn the pre-pass off.
- Order E0 → E2 → E1 → E4 → E3 → E5: E0 and E2 are the least likely to fault.
- Note the owner's earlier "no report-only on-device self-test" (ico-pc-v0117-decisions.md:68):
  this needs his go-ahead.
- Also add the compaction-plus-robust-on combination as a log-only datum: it has never been run.

## 5. How many triangles compaction would remove in the boat and the cage

- **Today's log has no compaction counts.** It is off: "2 a triangle the index compaction left out:
  0.0k" in every block, e.g. L15:1388. So the answers come from older dumps of the same stages:
  - **Stage 42 (boat, v0.11.5 dump slow-195541):** 9866 of 22169 list 0 triangles (44.5 %), drop
    3370 plus outside 6452 (CULLMEASURE.md:50). Those are per-command-once counts. The draw index
    counts are higher, because scissor pairs are counted twice.
  - **Stages 43/45** (13a4demo/13b4demo, slow-195621/195651): 27.4 % and 53.7 % (:51-52).
  - **Stage 3** (frame-v17565): 50.6 % (:53).
  - **Which stage is "the cage" is not in the logs.**
- **On the device in v0.11.6 (opening/title, not the boat):** list 0 12.1-16.2 % and other lists
  48-57 % (L6:607, 711; L6p:606-918).
- **The two automatic captures, read as metadata only:**
  - slow-20261124-001254.zip = the boat, stage 42 frame 2748, its vertex work 118.0k (L15:1640-1642).
  - slow-20261124-001607.zip = deja, stage 40 frame 7563 (L15:3216-3218).
  - They hold only a .rddump, a log and a scene ledger (unzip -l). No compaction counts can be read
    without replaying them (`rd_replay_tool --stats` with ICO_RD_VU_COMPACT=1 under the Arm fakes, as
    rd_vu_audit runs). That was not run.
- **Time (inference).** At 44.5 % of the boat's list 0, using L15's 24-49k list 0 triangles:
  - about 11-22k triangles left out a picture, at 2 vertex invocations saved each and 118 ns a
    vertex (L15:339): about 2.5-5 ms of the boat's 20-65 ms list 0;
  - less for the drop class, because VSEARLY's early return (fc8404ee2) already cheapens dropped
    triangles' invocations;
  - no binning saved.
- **Unknown:**
  - the boat's exact left-out count in today's code;
  - which stage is "the cage";
  - the real per-invocation saving on IDVS for a culled triangle.
