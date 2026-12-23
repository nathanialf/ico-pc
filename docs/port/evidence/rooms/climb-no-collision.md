> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# Climbing room rc4: the room has no floor because its collision carrier has no node matrix

Read-only diagnosis, 2026-11-06, main 004b093f9 (= v0.10.4 rc4). Nothing in the repo changed, nothing built, the game not run. Offline work: the retail ISOs' packs and ELF tables read through `tools/content_table_check.py`'s `Disc` / `elf_reader`; the decomp at `ico/` (the decomp repository) (5ebb9a4bd, byte-matching ELFs, README.md:10-18) for the EE's code. Scripts and outputs: `scratch/v0104/evidence/rooms/climb-no-collision/` (run `python3 -I packs.py STG8TEST.DF STGBOSS_TEST.DF` first: it writes the members `verts.py` reads into `data/`).

## Verdict

The floor does reach the collision list. What fails is the matrix the collision is read through:

- The room's collision `object/sdf/8test/collis/st08a.cl` belongs to model 1140, whose model file `object/sdf/8test/model/st08a_p1.p2o` has 0 parts.
- A display object built on a 0-part model gets `nodeNum` 0. Its node-matrix array is then a 0-byte allocation, and no matrix is ever written into it.
- `_Clip` reads node 0's matrix of every object in the list anyway. For a 0-byte block, that address holds the allocator's next block header. So the room's floors and walls are tested in a frame whose first row is the text `<ALLOC>________` or `<FREE AREA>____`, and no ray from the room ever meets them.

**The PS2 shows the same.** The EE code is the same (the decomp), and the stub is the same 48 bytes in every retail pack. The August 2001 prototype's pack has it too. So the room is broken as shipped. It is not a port divergence.

**Ruled out:**
- The member order (.cl #174 after model #101). The whole pack loads before any object is created.
- The object never being created. It is created.
- `disp`, `active` and the label conditions. All of them hold.
- A 0-part guard returning NULL. Neither the game nor the port has one.

**Fix:** a five-line PC-port block in `DObj.c initPolygonState`. A carrier whose model has no parts gets the one matrix a one-part model would hold (the layout's). On all seven discs the condition is true for this one object only (the scan below). The fix and its test are given below. Retiring the row is not needed.

## The path, step by step

1. **The pack load is finished before any object exists.**
   - `InitIcoMisc` calls `iosCdvdLoadPackFile(pack, GetDataFileName(stage, pack), 1)` at `ico2/common/src/icoMisc.c:895`, and `InitSceneObjects(stage)` only at `:910`.
   - `iosCdvdLoadPackFile` waits on `CdvdMsgQ_LoadEnd` (`ico2/fumi/ios/cdvd.c:1235-1245`). The loader hands every member to its reader in one loop (`cdvd.c:621-630`).
   - The phone log shows it too. The 30.0 s heartbeat, on the `InitIcoMisc` thread before "the test room's stage 91 is up", reads `sys7 419 sys8 419`: 419 members, 419 counted (`systemStatus[7]` at `cdvd.c:612`, `systemStatus[8]++` in each reader, e.g. `charFileManager.c:178`, `:621`).
   - So the order of .cl and model members is irrelevant. The arena has the same order (`STGBOSS_TEST.DF` model #134, .cl #162, `climb-no-collision/packs.txt`) and works (rc1: "the arena starts standing and playable", `plan.md:123`).

2. **The model loads as a PObj with 0 parts.**
   - The member is 48 bytes: `PS2O`, objTbl 0x20, objNum 0, clstNum 0, texTbl 0, a `SUM` tag (`packs.txt`; the header is `ObjHdr`, `ico2/seki/include/DisplayP2O.h:98-105`). The visible models `st08a_p2..p4` have 1, 8 and 1 parts (`verts.txt`).
   - `ReadModelFile` (`charFileManager.c:169-210`) → `InitPObj` → `AllocPObj` (`ico2/common/src/PObj.c:378-453`, `:457-482`): the part loop runs 0 times, `partCount` = 0 (`:371`), and `sub`/`boxes`/`nodes` are 0-byte allocations (`:349`, `:132`, `MakePacket :225`). The PObj itself is allocated and returned, so `charFiles[1140].pObj != 0`.
   - No guard exists. `git grep` for `partCount == 0`, `objNum == 0` and similar finds nothing in `ico2/` or `port/`.

3. **The collision lands on model 1140.**
   - `ReadCollisionFile` (`charFileManager.c:609-681`) ignores the member's id. It applies the file to the first `modelData[i]` whose `collPath` equals the member's name.
   - In the PAL table, `object/sdf/8test/collis/st08a.cl` is named by record 1140 only (`modelData.txt`). The only collision paths named twice are `ath_cl2.cl` and `tree2.cl`.
   - So `charFiles[1140].pColl` is the loaded file. (A miss would have stopped the game at the assert, `:680-682`.)

4. **The carrier GObj is created and linked.**
   - `InitSceneObjects` → `initSceneGObjRange(stage, labelTop, labelEnd)` (`sceneManager.c:712`, `:590-596`; no filter) → `initSceneGObj` (`:428-551`).
   - Row 3716 is kind 7. Kind 7 is "SOBJ", read from the PAL ELF's `objKindData` row 7 (`climb-no-collision/kind7.txt`): `layouted` 1, `dl` `p2o_DispVU1Default`, `before` `ObjectBeforeFunc`, and no create, geo or act.
   - → `CreateLayoutedGObj` (`:506`, `:268-286`) → `CreateGObj`: `labelType` 1, `active` 1, `labelId` 3716 (`ico2/common/src/GobjProc.c:83`, `:86`, `:107`).
   - → `CSVSYSTEM_InitDObj` (`ico2/common/src/DObj.c:476-509`): `disp = 1` (`:486`), then `CSVSYSTEM_ReadCharFiles` (`:492`) sets `colData = charFiles[1140].pColl` (`charFileManager.c:1367`).
   - The model is non-NULL, so `initPolygonState` runs (`DObj.c:495-497`).
   - `ObjectBeforeFunc` → `BeforeFunc2` does nothing without an act (its body is inside `if (act != 0)`, `ico2/fumi/src/act2.c:7-9`, `ico2/omori/src/objact.c:130-133`). No port code writes `disp` or `active` outside the model viewer.

5. **`initPolygonState` gives it no node matrix.**
   - The model's `disp` (= clstNum) is 0, so the type is 0, or 2 if the bytes read through the 0-byte `parts` happen to be non-zero (`initPolyHead`, `DObj.c:309-313`). Either way it is the `case 0/2/3` arm: `nodeNum = max(skelNodeNum 0, partCount 0) = 0` (`:384`), then `allocMatrixArrays(d, 0)` (`:385`, `:317-334`).
   - That allocates `nodeMtx` and `nodeQuat` with `n * 64` and `n * 16` = 0 bytes, and its copy loop (`_CopyMatrix(nodeMtx + i * 64, d->matrix)`, `:330-333`) writes nothing.
   - The decomp has the same arms (`ico/ico2/common/src/DObj.c:503-512`).

6. **A 0-byte block's address is the next block's header.**
   - `_iosMallocDebug` rounds the size up, adds the header (`need = (((size + 15) & ~15) + NODE_SIZE) >> 4`, `ico2/fumi/ios/memory.c:349`), and puts the remainder's free header right after it (`newnode = node + (need << 4)`, `:384`, tagged `<FREE AREA>____`). It returns `best + NODE_SIZE` (`:433`).
   - For size 0 that return value is `newnode` itself. The block's 64 bytes are the next node's header (`IosMemNode`, `ico2/fumi/include/memory.h:31-43`):
     - the 16-byte tag (`<FREE AREA>____`, or `<ALLOC>________` once something is allocated there);
     - the 16-byte name;
     - then the link pointers.
   - The 0-byte block is never freed during the stage, so that header stays a header. On the EE the header is 0x40 (decomp `memory.c:419`, `:497` `return (char *)best + 64`); on the port it is 0x50. In both, the first 16 bytes are the tag.

7. **The collision list takes it.**
   - `MakeCollisionDependGObjList` (`ico2/fumi/src/fieldCollision.c:145-170`) requires `sub != 0 && colData != 0 && active && labelType == 1 && labelId >= 0 && disp != 0`. All of them hold.
   - It runs after every `initSceneGObj` (`sceneManager.c:551`), at the end of `InitIcoMisc` (`icoMisc.c:963`) and every Main tick (`main.c:516`).

8. **`_Clip` reads node 0's matrix regardless.**
   - `cnt = 1` unless `colPerNode` (`fieldCollision.c:1228-1231`; `colPerNode` is 0 from the template and set only by `StageAnimation.c:129`, `:178`).
   - `colRotate` is 1 (`DObj.c:487`), so `m = nodeMtx + 0` (`fieldCollision.c:1246`). `FC_SET_TRANSPOSE` / `FC_APPLY` carry the ray into the object's frame: local_j = row_j · (p - row_3) (`port/math/matrix_drive.c:27-42`, `matrix_stack.c:48-62`).
   - Row 0 is the tag, read as floats:
     - `<ALLOC>________`: (5.35e7, 1.37e19, 1.61e19, 0);
     - `<FREE AREA>____`: (3.36e3, 2.07e11, 1.37e19, 0).
   - So local x moves by at least 2e11 per unit of world y. The floor probe is a 10000-long vertical ray (`GetLowerPlaneCollision`, `ico2/sugipon/src/motionManager2.c:378-388`), so its local x spans at least 2e15.
   - `makeCollisionBlockTable` (`fieldCollision.c:668-756`) then either returns at `dx > 100000` (`:723`) or gets both ends saturated by `ps2_ftoi` to a block column of about ±4194303. That is outside the 0..31 grid (`:727`, `:737`, `:751`). Either way no block is listed, and `_clipF` (`:1024-1046`) tests no floor. Walls go through the same `_Clip` (`__ClipWall`, `:1298`).
   - The decomp has the same reads (`ico/ico2/fumi/src/fieldCollision.c:1050-1068`).

**What the phone log shows (rc4, `ico-pc-rc4-phone.log:742-842`):**
- `no camera zone holds a floor under its centre` (the port's zone probe goes through the same `GetLowerPlaneCollision`, `port/game/unused_live.c:494`).
- Every tick: `no floor below` (`:369`).
- The root falls 788 → 90003 in 10 s.
- The fall height stays 0 and no game over comes. Both are set only on a landing (`landingFieldAction`, see `climb-rc3-diagnosis.md` mode 1), and there is nothing to land on.

**The earlier reports have the same cause.** rc1 ("not in view") and rc3 ("camera high up, looking down at bare floor; no character; no game over (yet)") are the same fall. The rc3 diagnosis's mode 1 (a root a hair under the ramp) assumed a working collision and is superseded. ROOMS3's root-height rule is still right, but it never ran: the zone search found no floor.

## The arena, the control

- The arena's carrier is model 710, `st13b_p1.p2o`: 1.4 MB, 20 parts (`climb-no-collision/empty.py` run with that member name; `packs.txt`). It gets `nodeNum` 20 and 20 matrices that are copies of its layout matrix (`DObj.c:330-333`).
- The game's own invisible collision carriers have a part too. `obj_com01/model/box_water.p2o` (864 bytes, 1 part, 4 vertices) carries `box_water.cl`.
- Retail stage 8 carries its `st08a.cl` on `st08a_p2.p2o` (model 624, 630 KB), not on an empty model (`STGST08D.DF`, `modelData` 624).

## The PS2: broken as shipped

- **The code is the same.** The decomp builds byte-identical ELFs, and it has the same `allocMatrixArrays` / `initPolygonState` arms, the same `_Clip` node-0 read and the same allocator return. The EE would read the same header tag as the room's transform.
- **The data is the same.** `STG8TEST.DF`'s `st08a_p1.p2o` is the same 48-byte stub, with the .cl after it, on every disc that carries the pack (`alldiscs.txt`):

  | Disc | Model member | .cl member | Model id |
  |---|---|---|---|
  | European | #101 | #174 | 1140 |
  | North American | #74 | #137 | 1105 |
  | Japanese, Korean, Asian | #80 | #153 | 1136 |
  | August 2001 prototype | #74 | #136 | 1100 |

  The prototype's stageData has no row for the room, but its `DATA.DF` holds the pack. The June 2001 demo has no such pack.
- **No retail path reaches stage 91.** On a PS2 it would take a developer stage select. There it would show what the phone shows: no floors and no walls, and the boy falls for good.

The answer to "perhaps it's intended to be broken?": the room's main model was shipped as an empty stub while its collision stayed attached to that stub. Nothing in the game marks the room as deliberately disabled. It is leftover content whose geometry file was emptied. The port can restore the collision, but not the lost model.

## The fix

**Where:** `ico2/common/src/DObj.c` `initPolygonState`, after the `switch` (after `:388`). `colData` is already set there (`:492` runs before `:496`), and `d->matrix` holds the layout's matrix (`initMatrixDObj`, `:204-224`).

```c
    /* PC port: a collision carrier whose model has no parts gets nodeNum 0
       above, so allocMatrixArrays allocates its node matrices in a 0-byte
       block and writes none; fieldCollision.c _Clip reads node 0's matrix of
       every object in the collision list whatever its node count (cnt 1 when
       colPerNode is 0), and a 0-byte block's address is the allocator's next
       block header (memory.c), so the object's floors and walls were tested
       in a frame made of that header's text and no ray met them, on the EE
       as here.  One model on every disc is such a carrier: the climbing test
       room's object/sdf/8test/model/st08a_p1.p2o (48 bytes, objNum 0), which
       carries object/sdf/8test/collis/st08a.cl.  It gets the matrix a
       one-part model's node 0 holds, the layout's (allocMatrixArrays'
       copy); nodeNum stays 0, so nothing that walks the nodes sees it. */
    if (p->partCount == 0 && d->nodeNum == 0 && d->colData != 0) {
        char *m = iosMallocDebug(ios_partition_seki, 64, __FILE__, __LINE__);

        _CopyMatrix(m, d->matrix);
        *(char **)&d->nodeMtx = m;
        ico_dobj_carrier_note(d->modelId); /* the log line below, once per stage */
    }
```

**Why `nodeNum` stays 0.** `nodeNum` 1 with 0 `nodes` (`allocObjectData(d, lay, 0)`, `:386`) would let any node walk read past `nodes`. Kept at 0, the only readers of the new matrix are the collision passes that ignore `nodeNum`:
- `_Clip`;
- `DrawGObjWallCollision` / `DrawGObjFloorCollision` (`fieldCollision.c:1625`, `:1682`);
- the port's `port/game/camera_wall_stage.c:202` (`cnt = colPerNode ? nodeNum : 1`).

Correction (issue 263): that list is short. Whatever stands on the floor is linked to the carrier, and `ico2/sugipon/src/geometryManager.c` then reads its node 0 too: `LocalizeGeometry`, `GlobalizeGeometry` and `GetRootPosition` the matrix, and `LocalizeGeometry`, `GlobalizeGeometry` and `GetRootQuaternionByDObj` the quaternion, which the fix above left in its 0-byte block. The carrier now gets both: [DIVERGENCES.md](../../DIVERGENCES.md) GL-18.

**What else changes:**
- Every other object keeps its allocation sequence byte for byte. The branch needs a 0-part model carrying a collision, and on all seven discs `DATA.DF` holds exactly one 0-part model of any kind (.p2o .p2c .p2g .plo .p2v .p2s). It is this stub, and only five of those discs' stage tables lead to its room (`alldiscs.txt`).
- `CSVSYSTEM_InitDObj_jun26` shares `initPolygonState`. The demo has no such model, so nothing changes there.
- The 0-byte block stays allocated until the stage's partition reset, like the rest of the stage's objects.

**The log line** (the repo's rule that the phone log must tell): `dobj: model 1140 (row 3716) has no parts but carries a collision: node 0's matrix is the layout's (x, y, z)`, through `fprintf(stderr, ...)`, once per stage start.

**What the fix gives:**
- The creation-time fit of the boy, who is created after the carrier, finds the big floor at the origin (y 0, drop 0).
- ROOMS3's zone move then finds zone 20's ramp, floor 63 at y -1323.67, from the box top y -1990 (the table `rooms.py` prints, `climb-rc3-diagnosis.md` mode 2). It puts the root at the floor minus the skeleton's root height.
- The ramp is drawn: 15 vertices of `st08a_p3` lie within 3 of floor 63's plane inside its box, and 83 lie within 300 of (1111, -1324, 81) (`verts.txt`).

## The test

`collision_carrier` (new, `port/game/test/collision_carrier_test.c`, CPU only). It links `ico2/common/src/DObj.c` and `ico2/fumi/ios/memory.c` over a test arena, as `memory_test` does (`port/platform/CMakeLists.txt:299-311`), plus `ico2/fumi/src/fieldCollision.c`. The rest of what they call is stubbed, as `eye_trail_test` stubs its neighbours. `CSVSYSTEM_ReadCharFiles` is a stub that sets `model` / `colData` from the test's tables.

**Synthetic cases, always run:**
1. **A 0-part model with a one-floor collision** (a 0x70-byte floor at y 0 across the grid, built in the test):
   - `nodeNum` is 0.
   - `nodeMtx` is a 64-byte block holding the layout matrix: identity for (0, 0, 0) / 0 / 1, and the row's matrix for a translated and rotated row.
   - In the collision list, a vertical floor probe (`ClipFloor` on a `ClipWork` from (0, -50, 0) to (0, 9950, 0)) hits y 0. A translated row hits at its translation.
2. **The defect reproduced.** The same object with the PC-port branch's condition forced false (a test hook, or a second compile of `DObj.c` with the block `#if`-ed out): `nodeMtx`'s first 16 bytes equal the allocator's tag, and the probe finds no floor.
3. **Unchanged objects keep the old allocation list.** For a one-part model with a collision, a 0-part model without one, and a 0-part model with a skeleton, the partition's node list after the create (sizes and order) equals the list without the branch.

**Disc case** (skipped with 77 without the image, as `inflate_test` does). For each retail image present, through `port/data/df_pack` (`ico_df_find_member` / `ico_df_read_member`):
1. The disc's `DATA.DF` holds exactly one 0-part model member, and it is `STG8TEST.DF`'s `object/sdf/8test/model/st08a_p1.p2o`. This is the gate that the branch reaches no other stage.
2. That disc's real `st08a.cl` under the fixed carrier gives:
   - the origin probe: y 0;
   - from zone 20's box top (1111, -1990, 81): floor y -1323.67 (to 0.01).

**Docs to update in the same package:**
- `docs/port/GAME_FEATURES.md:1087` and following (the collision note): add the empty carrier and the port's matrix.
- `docs/port/TESTING_PROGRAMS.md`: the new test.
- `docs/RELEASE_NOTES_v0.10.4.md:9` is true only with the fix.

**The rc check on the phone (rc5):**
- The new `dobj:` line.
- `unused: climbing: the game's no-entrance point (0, 0, 0) ... its root 0 above its floor there): the boy moved to zone 20's floor at (1111, -1396, 81) (72 above the floor y -1324, his skeleton's root height; the probe from there finds the floor -1324, 72 below); the girl with him, ...`. 72 stands for whatever his skeleton's root height is.
- Tick lines with `the floor -1324 under him, 72 below`, y steady, fall height 0.
- The arena's lines unchanged.

## Alternatives considered

- **A hook in `port/game/unused_live.c` at the first PH_PLAYING poll.** It would leave the code in `ico2/` untouched, but it runs after the boy's creation-time fit. It would also have to allocate from the game's partition from the host poll, or point `nodeMtx` at host static memory. It is later, and less like a normal carrier.
- **Allocating `max(n, 1)` matrices in `allocMatrixArrays`.** This sets `nodeNum` 1 over 0 `nodes`, so node walks would read past `nodes`. Rejected.
- **Re-linking `colData` after the load, or changing the collision list's test.** Both are unneeded: `colData` is linked and the carrier is in the list.
- **Retiring the row.** Only needed if the user prefers the PS2's behaviour. The fix is small and provably limited to this one object.

## Side findings

- **The room still lacks the stub's geometry.** No vertex of `st08a_p2..p4` lies within 2 of y 0, so no drawn polygon lies in the plane of the big collision floor under the origin. `st08a_p3` has 22 vertices in the y 0..250 band inside that floor's rectangle (`verts.py`). The missing `st08a_p1` is the likeliest drawing of that floor; that was not established.
- **A fall from the ramp to the big floor is fatal.** It is 1324, which is over `gameParam[2]` = 1000 (`commonact.c:1061-1104`). That is the game's rule.
- **The asan preset flags the bad read.** Under `ICO_HEAP_ASAN`, `heapAsanReq(best, 0)` (`memory.c:430`) would make `_Clip`'s read of the 0-byte block a heap overflow. That is a cheap way to see the defect in a headless run, and the fix removes it.
