> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# Climbing room rc3: "camera high up, looking down at bare floor; no character anywhere; no game over (yet)"

Read-only diagnosis, 2026-11-05, main 96a6edfb5 (= v0.10.4 rc3). Nothing in the repo changed, nothing built, the game not run. Offline work: the PAL ISO's pack members read through `rooms.py` (this folder)'s `Disc` (camdata/troko.gcm, object/sdf/8test/collis/st08a.cl, object/sdf/st08a/collis/st08a.cl), and the game's own floor test re-done in Python and in a scratch C harness over `port/math/ps2float.c` (the port's PS2 arithmetic, not the game). Scripts and outputs: `scratch/v0104/evidence/rooms/climb-rc3/` (run `python3 -I extract.py data` first; the others read `data/`).

## Verdict (ranked)

The code alone does not explain the report. Read end to end, the rc3 code should move the boy onto zone 20's ramp, where the camera frames him from about 770 away. That contradicts one firm word of the report ("no character anywhere"). Every other mode contradicts either the code or the hedged "no game over (yet)". Ranked:

1. **Mode 1 (refined): a root placed under the ramp's plane, then a fall.** The first poll probably comes before the boy's first motion frame. In that case H is 0, and the move puts the root at the probe's hit point. In the game's arithmetic, that point is 0.000122 *under* the ramp's plane (`climb-rc3/ps2probe.txt`). Every probe that starts at the root then skips the ramp and finds the big floor at y 0. The game's own fits start 50 or 100 above the root and still find the ramp. So he only falls if a root-start probe drives him: the airborne landing probe does (`getFlyFieldCollision` starts at `clipFrom`, which `SetDirectRootPosition` sets to this point). After such a fall, the picture is the report's picture. The gap: a 1,324 fall is fatal, and a game over follows about 3.5 s after the move.
2. **Mode 4 (camera) with the move done:** he stands on the ramp inside zone 20. The camera sits at pin 89, 460 above him, looking 37 degrees down from 770 away. The line of sight is clear of collision floors, but the models were not read. "No character" would need him hidden or not drawn; no code for that was found.
3. **Mode 3 (put back):** I found nothing that writes his position after the move. The rc1 picture (the boy at the origin) would match the report exactly.
4. **Mode 5 (the move never ran):** each early return is ruled out by the code (below).
5. **Mode 2 (the probe from the box top hits another polygon):** ruled out. The game's block grid, floor list and test, re-done offline, give floor 63 at y -1323.67, the same as the table `rooms.py` prints.

The rc3 log separates all five. The table at the end gives the lines each mode would write.

## The rc3 path, step by step

- **On the title (`beginRoom`, `port/game/unused_live.c:539-575`).**
  - `ico_host_enter_test_stage` runs (`ico2/common/src/debug.c:3133-3146`), then `ico_host_skip_entry_walk` sets gflag 381 on PAL (`debug.c:3157-3160`), then `placeAtStart` writes the boy, girl and sword records at -exitData[0] = (0, 0, 0).
- **The stage load (`StageManager.c:550`, `:199-226`).** `systemStatus[6] = 1` is set before `stage_no` changes. Then `InitIcoMisc` runs as a thread:
  - `InitSceneObjects` (`sceneManager.c:676-726`) creates the boy, girl and sword from their records (`initGamesysSceneGObjs` `:615-625`; `initSceneGObj` sets `boyGObj`/`girlGObj` at `:526-529`).
  - `CSVSYSTEM_InitDObj` → `initGeometryState` (`DObj.c:128-147`) → `InitMotionGeoInfo` (`motionManager2.c:1170-1187`) puts the root at (0, 0, 0). The template height is 0 and `standNode` is -1 (`motionManager2.c:704-...`). The floor fit here only sets `footPos` and `plane`, probing from 100 above (`:398-430`).
  - Then `InitCamera` → `InitIco2Camera` → `CameraSetCameraSet_Default` (`camera-root.c:498-511`, `camera-ico2.c:1304-1310`, `:166-185`). This loads set 67 (troko.gcm) into `TopCameraSetDataOfCurrentStage`.
  - Then `MakeCollisionDependGObjList()` (`icoMisc.c:805`) and `systemStatus[6] = 0` (`:808`).
- **The first poll** (`host_loop.c:151`, after the vsync's threads) switches PH_SWITCHING → PH_PLAYING and calls `zonePoll` (`unused_live.c:818-827`), which calls `startInZone` (`:402-489`). The emulation (`climb-rc3/probe.txt`, `cam.txt`, `ps2probe.txt`) gives:
  - Root (0, 0, 0). The probe hits the big floor (floor 169) at distance 0, so H = 0.
  - Inside no zone: every box lies at y -720 and above (higher in the world).
  - Candidates: zones 20 and 47 tie on the box bottom (-720). Zone 20 wins on floor plan. Floor 63 at y -1323.668.
  - Move to (1111, -1323.668, 81), the boy and then the girl.

## Mode 1: H measured before the fit

**Root y at the first PH_PLAYING poll: 0 or about -72, not knowable offline.**
- At creation the root is exactly (0, 0, 0), with height 0 (`motionManager2.c:1172-1187`; `GetRootPosition` = root.pos + height, `geometryManager.c:122-140`).
- The first motion frame fits it. `rootUpdateXZ` (`motMan_rootUpdate.c.inc:1427-1636`) calls `getFieldCollision`: a probe from 50 above the root to 50000 below, accepted when the hit is within 35 of the plane (`:522-544`). Then `setIKAndAdjustRootHeight` (`:756-896`) sets the root to the floor + the motion's root offset (mv.y). The jump is direct when `|h| > skelNode->pos[1] * scale`. Otherwise it goes through the foot IK, at most 10 a frame (`:845-860`), so "in between" is possible for a few frames.
- The frame runs in the Main loop's `iosOmMain` (`main.c:538`). That loop must run a tick after `InitIcoMisc` ends, and the poll runs right after the vsync in which `InitIcoMisc` ended. So H = 0 is the likely case, but not certain.
- The move line says which: "(0 above the floor y -1324)" or "(72 above ...)".

**`GetLowerPlaneCollision` with the root ON the floor.**
- `clip_floor_1` (`fieldCollision.c:573-627`) rejects a start only when ds < 0. A start exactly on the plane (ds = 0) hits at distance 0.
- For the origin, the plane is (0, -1, 0, 0) and all values are integers, so H = 0 exactly (`probe.txt`: (0,0,0) → floor 169 at 0; (0, +0.0001, 0) → none).

**What H = 0 does on the ramp (new finding, `ps2probe.txt`).**
- With FC_MUL/ADD/SUB/DIV = `ps2_mul`/`ps2_add`/`ps2_sub`/`ps2_div` and round-toward-zero (`fieldCollision.c:41-58`, `ps2float.h:1-35`), the hit from the box top is y -1323.667846. There the ramp's n·p + d is -1.22e-4: the point lies under the plane.
- So the moved root (`to.y = bestFloor - 0`) is under the ramp:
  - a probe from the root finds floor 169 at y 0;
  - from 50 above (`getFieldCollision`) and 100 above (`AdjustMotionHeightToNearestField`, `motionManager2.c:398-430`, `:2375-2382`) it finds the ramp.
- With H = 72 every probe finds the ramp.
- The arena does not show that this is safe. Its root sits on an integer plane (ds exactly 0), so even its root-start probes hit.
- **Consequence:**
  - The standing branch (the idle motion's foot act point) lifts him onto the ramp.
  - The airborne branch (no foot act point, `:1564-1612`) lands through `getFlyFieldCollision` (`:898-913`). That probe starts at `clipFrom` = the move point (`geometryManager.c:776-793`), misses the ramp, and finds y 0. He falls.
  - The brief's "feet 72 under the ramp" is not the risk: the 50/100-above probes lift a root that sits on the floor.

**A fall would end the run.**
- Gravity on PAL is 2.4 × 0.5 × 2.4 × 0.7 ≈ 2.016 a tick² (`:1567-1573`; 25 ticks a second), so 1,324 takes about 36 ticks (1.45 s).
- `landingFieldAction` (`:961-978`) takes `fallHeight` = the new floor y minus the old `footPos.y` = 0 - (-1324) = 1324. That is over `gameParam[2]` = 1000, so event 10 sends msg 44 (`commonact.c:1061-1104`).
- `actCommonDie` then calls `ACT_LAYOUT_GAMEOVER` once its count passes 2 s of ticks (`commonact.c:3828-3833`).
- So a game over about 3.5 s after the move, unless the landing came before the boy's action was taking mail (not traced). Every floor under the ramp's edges is the big floor (`evidence/review2/ledge.txt`), so any fall from it is 1,324.

## Mode 2: the probe from the box top

- `GetLowerPlaneCollision` → `ClipFloor` mode 12 → `_Clip` (`fieldCollision.c:1178-1305`) walks `colObjList`.
  - The list is rebuilt at the end of `InitIcoMisc` (`icoMisc.c:805`) and every Main tick (`main.c:516`). It holds objects with colData, active, labelType 1 and `disp != 0`; disp is 1 from DObj init (`DObj.c:450`, `:486`).
  - The room's only collision is model 1140 (`8test/collis/st08a.cl`) at the origin, unrotated (the table `rooms.py` prints from a disc).
- The floor test needs no actor context: `_clipF` (`:1024-1046`) over `makeCollisionBlockTable` (`:668-756`), a 2D 512-unit grid from the file's origin (-6922.39, 0, -1662.4).
  - For a vertical ray: one block, (1111, 81) → block 111. Its 16 floors include 63 (`floors111.h`).
  - Only upward-facing floors (`backFace` 0), the nearest hit (the end point shrinks with each hit), and the same crossing test as rooms.py (`FloorPointInside` `:539-570`).
- Result: floor 63 at y -1323.67, normal (0.392, -0.905, -0.165), attr 0. That is the value in the table `rooms.py` prints, in both the Python emulation and the PS2-arithmetic harness. No wall, ceiling or backface can be returned.

## Mode 3: the position overwritten after the move

None found:
- `SetDirectRootPosition` (`geometryManager.c:776-793`) sets pos, last, savePos and clipFrom, clears `posReserve`, zeroes move and delta, and fits. The position reserver re-reserves at the new point and only restores while `posReserve` is set (`motionManager.c:1270-1290`).
- `E3_StageStartBoy` (`boyact.c:1506-1545`) returns on flag 381 before the walk. `startWithGirl` is 0, because BOYINFO.girlID is unset (`:8540-8549`), so its `SetDirectRootPositionNoFitting` does not run.
- `actBoyStart` (`:8472-8600`) sets no position, only `camRootX` from the root.
- `MoveNextStage_Set` has no caller in the tree (`git grep`), so `MoveNextStage_Get` (`sceneManager.c:296-303`) never applies.
- The records are read only at creation (`initSceneGObj`), which comes before the poll.
- The boy and the girl at one point: `cylinderCollisionCheck` (`geometryManager.c:578-...`) normalises a zero vector. On the host that gives 0 (`port/math/libvu0.c:67-73`: 0 × `ps2_div(1, 0)` = 0), so there is no push and no NaN.
- The motion blend's `localPos` (`motionManager.c:1497-1505`, `motionOrientManager.c:685-688`) can blend the *drawn* y toward the old point for a blend's few frames only.

## Mode 4: the camera (N4)

The group search is `findCameraGroupContaining` on the negated root (`camera-ico2.c:1432-1457`). The nearest-group fallback `ico2camera_GetGroupNearest` (`:439-470`) runs only on a reset or changed frame (`:1927-1940`). On the other frames, with no zone, the eye is held and only the aim follows the boy (`:1941-1949`). The eye is CameraMove's weighted blend of the group's pins (`:1092-1253`). The aim is the boy plus the pins' offset.

Zone 20's pins are 89..93 (end 94 is exclusive; `gcm-pins.txt`). Each looks at about (1102..1608, -1244..-1884, ...); pin 89 is at world (576, -1856, 389) and looks at (1102, -1354, 78).

| boy at | group | eye (world) | above him | down | distance |
|---|---|---|---|---|---|
| origin, root y 0 | 20 nearest (box distance 720) | (685, -1792, 432): pins 89 0.53, 92 0.45 | 1,792 | 66 degrees | 1,966 |
| origin, root y -72 | 20 nearest (648) | (674, -1795, 429) | 1,723 | 65 degrees | 1,899 |
| ramp, H 0 | 20 inside | (683, -1794, 439) | 470 | 40 degrees | 730 |
| ramp, H 72 / fitted | 20 inside | (576, -1856, 389): pin 89 0.998 | 460 | 37 degrees | 770 |

(`cam.txt`; the weights are CameraMove's 5-pin statistics.)

Both pictures are "high up, looking down". With the boy on the big floor (at the origin, or under the ramp after a fall: the eye is held at zone 20's), the floor fills the frame and he is about 2.5 times smaller than on the ramp. That is rc1's "not in view", and it is the closer match to "looking down at bare floor, no character". On the ramp he would be at the frame's centre, with the big floor about 3,100 behind him. The line of sight is clear of collision floors in both cases (`line-of-sight.txt`); the models were not read.

## Mode 5: the move never ran

- **"no camera set loaded"**: impossible. `InitCamera` loads the set before `:808`, and a NULL set would already have crashed `CameraSetCameraSet` (`camera-ico2.c:173-175`). count = 51.
- **"inside camera zone"**: impossible from the origin; every box lies at y -720 and above.
- **"no camera zone holds a floor"**: contradicted by mode 2.
- **"never ran (no boy in the first 300 ticks)"**: needs `boyGObj` or its dobj unset, or a stage-change or free flag, for 300 ticks. `boyGObj` is set at creation and `stageManagerFreeResourceFlag` is cleared before `InitIcoMisc` starts (`StageManager.c:209-215`).
- `TopCameraSetDataOfCurrentStage` is the room's .gcm, not a default: set 67 is stage 91's camSetId (`stg-pal.txt`), loaded by the room's own `InitCamera`.

## The rc3 log, mapped

The room's name in the lines is "climbing". The zone line comes first in the PH_PLAYING poll; the tick lines are written after it in the same poll. boyLine prints a raw -0 as "-0".

| mode | zone line | tick lines (tick 0, then every 30 to 300) |
|---|---|---|
| move ran, H = 0 | `unused: climbing: the game's no-entrance point (0, 0, 0) is outside every camera zone (the lowest zone's centre 1355 above it): the boy moved to zone 20's floor at (1111, -1324, 81) (0 above the floor y -1324); the girl with him` | tick 0: `the boy at (1111, -1324, 81), ground height G (the floor 0 under him, 1324 below), fall height F`. The probe from a root under the plane sees y 0, which is not by itself a fall. |
| move ran, H = 72 | `... point (0, -72, 0) ... (the lowest zone's centre 1283 above it): ... at (1111, -1396, 81) (72 above the floor y -1324); the girl with him` | `the boy at (1111, -1396, 81) ... (the floor -1324 under him, 72 below)` |
| 1, fell | either move line | later ticks fall toward y about -72 near (1111, 81), with fall height about 1324; then `unused: climbing game over: the boy at ...` and unused_content.c's game-over line |
| 4, there but unseen | either move line | ticks 30..300 stay at about (1111, -1396, 81), "the floor -1324 under him, 72 below" |
| 3, put back | either move line | ticks 30..300 at about (0, -72, 0), "the floor 0 under him, 72 below" |
| 5 | `no camera set loaded (N groups): the boy stays at (...)` / `the start is inside camera zone G of 51 (...)` / `no camera zone holds a floor under its centre: the boy stays at (...)` / `the camera-zone check never ran (no boy in the first 300 ticks)` | at (0, -72, 0) |
| 2 | a move line naming another zone or floor | (not expected) |

## What fix follows, per mode

- **Mode 1.** Never put the root on the plane. Use act.c's own debug-move rule `pos[1] = floor - skel->pos[1]` (`act.c:1290-1296`, `:1341`, `:1447`; the skeleton exists from creation) instead of the probe-measured H, so the root starts above the floor whatever the frame. Or move him only once his first fit has run.
- **Mode 4.** Log the camera next to the boy: the group (`GetCameraGroupCurrent`, `camera-ico2.c:2196`), the eye (`GetCameraPos`, `camera-root.c:1706`) and `boyGObj->drawMask` (`typedef.h:227`) in the tick lines. Also read the test room's models around the ramp and pin 89, to see whether he is hidden or the ramp is undrawn. A different start point does not help if he is there and unseen.
- **Mode 3 or 5.** Place him by the record, the game's own way, so that no in-stage move is needed. At `beginRoom`, write the boy, girl and sword records at the zone's floor point, the root above the floor. `initSceneGObj` then creates him there and `InitMotionGeoInfo` fits him, as at any entrance.
  - **Loadable on the title:** the room's camera set and collision files are pack members the port can read (`port/data/df_pack.h` `ico_df_find_member`/`ico_df_read_member`). The .gcm name comes from the ELF's `cameraSetList[stageData[stage].camSetId]`; the .cl from the kind-7 model's modelData record, as rooms.py finds it. Both formats are fixed: the 16-byte head + 76-byte groups, and the FcColl head + 0x70-byte floors + 32x32 block lists.
  - **Must wait for the room's stage:** `TopCameraSetDataOfCurrentStage` and `colObjList` still hold the title's set and objects on the title, so `GetLowerPlaneCollision` cannot see the room. The floor test (`clip_floor_1`, `FloorPointInside`, `makeCollisionBlockTable`) is static in fieldCollision.c. The port needs its own copy in PS2 arithmetic (as `ps2probe.c`), or a game-side helper that runs `_clipF` over a raw FcColl.
- **A game-data alternative** (data-driven, no new probe): the camera set is stage 8's ("troko", "st08a (TRUCK)", camSet 67 = stage 91's; `cams.py` output). Retail entrance rows into stage 8 lie inside its zones and above floors in the *test room's* collision (`exits-into-stage8.txt`):
  - exit 75: world (1610, -1293, -412), rot 90, fw (1, 15, 1), zone 20, 72.5 above a floor at y -1220.5 (attr 0);
  - exit 72: (1729, -2326, -406), zone 28, 72.7 above -2253.3;
  - exits 2 and 61: the room's own exit 260 point, zone 31, the -2533 walkway.

  This root height (72) is what every entrance has. Whether the test room's models draw these spots was not checked.

## Side findings

- The test room's collision (`object/sdf/8test/collis/st08a.cl`: 270 floors, 732 walls) is not retail stage 8's (`object/sdf/st08a/collis/st08a.cl`: 436 floors). The zone floors agree within 13 units (`zones-test-vs-retail.txt`). Retail has 0x800 floors at y -278..-400 under zones 27/1/3 that the test room lacks.
- The room's own entrance row 260 is retail stage 8's main entrance (exits 2 and 61: the same position, rot and fw). This casts doubt on ROOMS' "walkway that no model draws". It was not re-checked; the models were not read.
- Zone 47's attr-0x4 walkway is an exit-slot floor (`boyact.c` CheckCollisionAttr). The room's `ent[]` are all 0 (`stg-pal.txt`), so `RequestStageChange` does nothing there (`script.c:2233-2235`: `next != 0`). Harmless.
- troko.gcm's head `total` is 102, but its groups hold 194 pins. `ReadCameraSet` recomputes the total (`camera-ico2.c:2159-2171`), so a parser must use the groups' first..end.
