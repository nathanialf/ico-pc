# Testing

What the port's tests are and how they are wired: the test framework and its labels, the render
gates over saved frames, the render suite on each backend, the tests that need the player's disc,
the environment switches that force GPU paths, the frame dumps and the
[replay tool](ARCHITECTURE.md#terms), [pad scripts](ARCHITECTURE.md#terms) and
[traces](ARCHITECTURE.md#terms), the developer build helper, the documentation gate, CI, and which
tests a change needs. Every test program, by area, is
[TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)'s; how to run `ctest` is
[../BUILDING.md](../BUILDING.md#tests)'s.

## Files

| path | what it holds |
| --- | --- |
| `cmake/IcoTests.cmake` | the `add_test` wrapper (labels, the `tests` target), `ico_add_sharded_test` |
| `cmake/IcoShardCheck.cmake` | the `<name>.cases` check of a sharded test |
| `port/test/ico_check.h` | `CHECK`, `CHECK_STR`, `ico_check_summary` |
| `port/test/ico_shard.h` | the shard split of a slow test program |
| `port/*/test/`, `port/platform/fpenv_test.c` | the test programs and their helpers ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)) |
| `port/render/test/*.cmake` | script tests over the replay tool and the fog self-test |
| `tools/native_frame_check.py`, `tools/native_frame_dumps.txt`, `docs/native_frame_baseline.json` | the native-frame gates, their dump list and their baseline |
| `tools/coverage_check.py`, `tools/coverage_corpus.txt` | the regression renders and their corpus |
| `tools/sweep_cameras.txt`, `tools/sweep_baseline.txt` | the disc-wide cull sweep's cameras (each a stage and a captured frame's view and zoom as numbers) and its stored counts (`gsb_cull_sweep`, [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)) |
| `tools/cmp_dirs_band.py` | the side bands' before/after compare: the 4:3 band byte for byte, the side columns reported, a side pixel changed only over the fog (`rd_sideband_ab` on `port/render/test/fixtures/lists/wide.txt`, [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)) |
| `tools/region_camera_report.py` | the camera rule against the PS2's region rule on saved frames: both rules' pass dumps, every SCENE pixel the camera rule changes held to `rd_replay_tool --region-mask`, a markdown report and the camera rule's baselines; `--feedback-off` / `--feedback-nops` leave out the draws that sample a render target (`rd_region_camera_ab`, `rd_sideband_ab`, [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule)) |
| `tools/band_seam.py` | the mean luminance step across each edge of the 4:3 picture on a wide present, against a bound (`rd_sideband_cards`, issue 189, [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)) |
| `port/render/tools/rd_replay_tool.c` | the replay tool |
| `port/render/test/draw_pattern/*.txt`, `port/render/test/rd_draw_pattern.cmake` | the draw pattern gate's tables, a faked device profile each, and its script ([The draw pattern gate](#the-draw-pattern-gate)) |
| `port/render/test/fixtures/`, `port/render/rd_fixture.h`, `port/render/tools/rd_fixture_tool.c` | the committed test frames, their format and tool ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)) |
| `tools/check_test_paths.py`, `tools/check_test_paths_allow.txt`, `tools/rdfix_check.py` | no test names a path outside the repository, its allow-list of the lists not converted yet, a fixture holds no art |
| `tools/check_cmake_policy.py` | every script run with `cmake -P` opens with `cmake_policy(VERSION 3.10)`, so CMake 3.31 and CMake 4 read its conditions alike (`cmake_policy_check`) |
| `tools/vu_variant_diff.py`, `tools/vu_variant_equiv.py`, `tools/test/vu1/` | the June 2001 demo's VU1 programs against the retail ones: the diff, its per-hunk table, the symbolic comparison |
| `port/platform/hotkeys.h`, `port/platform/dump_zip.h`, `port/render/rd_dump.c` | F12, the aspect sweep, the dump format |
| `port/input/pad_script.h`, `port/input/input_record.h`, `port/platform/trace_host.h` | pad scripts, recordings, the trace |
| `tools/dev_build.sh` | build a few targets of one checkout and run a few tests |
| `tools/check_docs.py`, `tools/check_docs_allow.txt` | the documentation gate and its allow-list |
| `.github/workflows/ci.yml`, `ios.yml`, `apple-build.yml` | CI |
| `tools/release_assets.py`, `tools/release_assets.txt` | a release's sixteen files by pattern and group; `check [--draft]`, `attach` (the workflows' upload to the draft), `build` (dispatches `ci.yml` and `ios.yml` on the tag and watches them), `publish` (the draft published only when it holds all sixteen) and `rehearse` (the same on a throwaway draft) ([../BUILDING.md](../BUILDING.md#packages)) |
| `tools/apple_precheck.py` | the Apple builds' Vulkan backend (linked to MoltenVK) compiled on a Linux host, before a push ([../BUILDING.md](../BUILDING.md#continuous-integration)) |
| `tools/ci_shard.py`, `tools/ci_costs/*.txt`, `tools/ci_costs_update.py` | CI's split of a ctest suite into shards, the guard that every test has a cost, the cost tables (one a suite) and the script that fills and refreshes them |

## The framework

`cmake/IcoTests.cmake` is included before the first `add_test` and wraps it: each test gets a
`LABELS` entry for the directory it is registered in, and the executable targets its command names
(the program itself, or `$<TARGET_FILE:x>` in an argument) are recorded (`cmake/IcoTests.cmake`,
`add_test`, `_ico_test_area`). The labels are `render` (`port/render`), `ui`, `audio`, `save` (their
directories), `game` (`port/game`, `port/math`, `port/null`, `port/test`), `data` (`port/data`,
`port/fmv`), `rhi` (`port/rhi`, `port/shaders`) and `platform` (`port/platform`, `port/input`,
`port/config` and the top level), plus `tools` on any test whose command runs a script under
`tools/`.

A test registered from a deferred call takes the area of its program's first source.
`ico_finalize_tests`, run deferred at the end of the top directory, marks every executable that is
a test program (a name ending in `_test`, or one a test command names) `EXCLUDE_FROM_ALL` and makes
the `tests` target depend on all of them; `rd_replay_tool`, `mc_import`, `state_recover_tool` and `ico_pc` stay in `all`
(`ICO_KEEP_IN_ALL`). A new test therefore needs only its `add_test` line. Tests run only where the
build can run them: a native build, a cross build with an emulator, or a cross build for the host's
own system (`CMakeLists.txt`, `ICO_RUN_TESTS`).

A test that needs something the machine may lack exits 77 and is registered with
`SKIP_RETURN_CODE 77`, which ctest reports as skipped; a script test prints `SKIP:` (`port/render/test/rd_replay_tool_list.cmake`) and is registered
with `SKIP_REGULAR_EXPRESSION "SKIP:"` (`port/render/CMakeLists.txt`, `rd_replay_tool_list`). A C test
uses `port/test/ico_check.h`: `CHECK(cond)` or `CHECK(cond, fmt, ...)` prints
`FAIL file:line: ...` and counts, `CHECK_STR` compares two strings, and `ico_check_summary(name)`
prints `name: ok` or the failure count and returns the exit code. The Settings tests share
`port/ui/test/settings_fixture.h`, which has its own `CHECK` over the game's headers
([CONVENTIONS.md](CONVENTIONS.md#tests)).

A slow program lists its cases once with a weight in seconds (`IcoShardCase k_cases[]`), starts
`main` with `ico_shard_start` and wraps each case in `ico_shard_take("name")`. Cases go heaviest
first to the shard with the least weight so far, so ownership is a pure function of the table and
N; a run with no `--shard` owns every case, and `--only <name>` runs that one case alone (a twin
of one case under another environment: `rd_blur_glow_fold_tile`). `ico_shard_take` stops the program when a call does not
match the table's next entry, and `ico_shard_finish` fails when a case was never reached, so the
table cannot drift from `main` (`port/test/ico_shard.h`, header comment).
`ico_add_sharded_test(<name> <N> PROGRAM <target> ...)` registers `<name>.1ofN` to `<name>.NofN`
and `<name>.cases`, which runs `--list-cases` as each shard k of N and checks through
`cmake/IcoShardCheck.cmake` that every run names the same owners, every case is in exactly one
shard and no shard is empty
(`cmake/IcoTests.cmake`, `ico_add_sharded_test`). `rd_blur`, `rd_mesh`, `rd_mesh_mali` and
`rd_mesh_minlimits` are sharded four ways (`port/render/CMakeLists.txt`).

## Test programs by area

Every test program, one entry each by directory, is in [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md).

## Render gates

The frame gates replay saved [.rddump](ARCHITECTURE.md#terms) files with the replay tool. Dumps
hold game assets and are never committed: `native_frame_gate_a` replays committed fixtures
([TESTING_FIXTURES.md](TESTING_FIXTURES.md)); `native_frame_gate_b`, `coverage_corpus` and
`rd_boot_present` are local-only validation on the game's own captures, kept outside the
repository: labelled `local` (`ctest -L local`), they never gate, and each skips (77) with a line
saying what it lacks and how many inputs it found when its input variable is unset (below).

`tools/native_frame_check.py` has four commands (`tools/native_frame_check.py`, docstring):

- `baseline` renders every dump of the list at the gate settings (`original_4x3_1x` and
  `enhanced_4x3_2x`), every named target and the presented picture, and writes the SHA-256 of
  each target's pixels to `docs/native_frame_baseline.json` with the harness commit
  (`cmd_baseline`).
- `gate-a` renders again and compares with the manifest exactly, reporting dump, settings, target
  and, with `--ref-dir`, the first differing pixel; exit 1 on any mismatch. The ctest
  `native_frame_gate_a` (`port/render/test/native_frame_gate_a.cmake`) runs it on the committed
  fixtures of `port/render/test/fixtures/lists/native_frame.txt` (the three 2026-10-07 VU
  captures, `fx-vu-3086`, `fx-vu-3112`, `fx-vu-1985`, and the title castle `fx-boot-0200`),
  expanded into the build folder, against `docs/native_frame_baseline.json`: the release before's
  pictures of those fixtures, every target at both settings, and the expansions' own SHA-256;
  the path ran (one `--stats` replay a fixture: `prepass_vertices` or `shadow_volume_draws` as it
  declares) and every one of the 144 targets checked. It held the real pictures of those
  captures before; that manifest, made 2026-10-17, differed from the release before's own
  pictures on 66 of its 396 targets (SCENE, DISPLAY and the present of all 11 captures at both
  settings) while the ctest skipped without `ICO_DUMPS`, and the release being made equalled the
  release before on all 396, so nothing of the game's look rode on it; now the pin is the release
  before's picture of a frame with the game's command structure and generic art.
- `gate-b` takes one game state captured at 4:3, 16:9, 32:9, 48:9 and 60:9 (an aspect sweep: a
  zip, a folder or PNGs with the aspect in the name, or `ICO_SWEEPS`) and checks the centre
  columns of every aspect equal the 4:3 picture byte for byte, with `--effects R` allowing a band
  of R pixels at each edge of the 4:3 picture. The ctest `native_frame_gate_b` is local-only: a
  sweep is the game's own captures (a fixture holds one camera at one aspect and cannot make
  one); without `ICO_SWEEPS` it skips with `SKIP: local-only validation: ICO_SWEEPS names no
  aspect sweep (0 sweeps to check)`.
- `selftest` checks the gate-b logic on synthetic pictures (ctest `native_frame_check_selftest`).

The pictures these gates hold are the PS2's region rule's: `native_frame_check.py` replays under
`ICO_RD_REGION_RULE=ps2` unless the environment names a rule, so gate-a's manifest stays the
console's picture. The camera rule, the renderer's default ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule),
[DIVERGENCES.md](DIVERGENCES.md) VD-29), differs from it only inside the triangles the PS2 dropped:
`tools/region_camera_report.py --tool T --out DIR --list LIST --report FILE [--keep-camera DIR]
[--setting NAME=ARGS]...` replays each dump under both rules and holds every SCENE pixel that
changes to the CPU oracle's mask (`rd_replay_tool --region-mask`), every target byte for byte
where the mask is empty, and writes the per-dump report; ctest `rd_region_camera_ab` runs it over
the committed fixtures of `port/render/test/fixtures/lists/wide.txt` and checks the camera rule's verdicts are the same under the Original
preset and Enhanced. With `ICO_RD_REGION_RULE=camera` gate-a lists the camera rule's changed
targets (a report, not a gate).

Two more gates cover the wide frame's side bands (issue 29), under `ICO_RD_REGION_RULE=ps2`. `tools/cmp_dirs_band.py` compares two
folders of the same dumps' pictures, one drawn with the side bands off (`ICO_RD_VU_BESIDE=0`) and
one with them on: the centre 512-texel band (the 4:3 picture) must be identical byte for byte, hard;
the side columns are reported, and a side pixel that changed must be one the picture without the
bands left at the fog colour (never lose what was drawn). The ctest `rd_sideband_ab` runs it over
the committed fixtures of `port/render/test/fixtures/lists/wide.txt`, made with the placement rule
`@scene drops` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md#the-placement-rules-opt-in)): a floor
across the eye plane, which the PS2 drops behind the eye and the side bands draw beside the picture
(at least one SCENE side pixel must change), and a card beyond the GS window, each facing the eye
and facing away. `rd_sideband_cards` holds issue 189's frame made with `@scene cards`
(`fx-cards-189`), whose only drops are its two cards, byte for byte with the side bands off and on,
and its picture's edges within 1.5 levels by `tools/band_seam.py`; under the camera rule the
facing card drawn over the whole frame, the other kept, and the edges again within 1.5 levels. The
disc-wide sweep `gsb_cull_sweep.*` (`gsb_cull_test --sweep`, main only, it needs the disc image)
counts per stage and aspect the triangles the box cull, the blend span and the PS2's region rule
leave out (the CPU oracle's `vu1ref_region_draw`: the camera rule is not swept; its drops are the
back faces alone), against the stored counts of `tools/sweep_baseline.txt`; a count above its line fails, and the
run prints "baseline can be lowered" when it falls ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

By hand, the tool's list is the list or folder `--dumps` or `ICO_DUMPS` names (default
`tools/native_frame_dumps.txt`, machine-local). The ctest's manifest is updated, after a change
whose pictures are accepted, by expanding the fixtures of `lists/native_frame.txt` and running
`baseline --dumps <their list> --tool <the release's rd_replay_tool>` (with `ICO_RD_SHADOW_FINE=0`,
the ctest's environment) and committing it.

`tools/coverage_check.py` (ctest `coverage_corpus`, local-only; `coverage_check_selftest`) renders
every dump of a corpus list (`--corpus` or `ICO_COVERAGE_CORPUS`; the ctest skips with `SKIP:
local-only validation: ICO_COVERAGE_CORPUS names no corpus list (0 dumps to render)` without one)
at its own aspect, `--enhanced --present 1376x896`, once with
`--aa off` and once with `--aa msaa4`, plus the interpolated frame of a dump that names a `PREV`,
and compares with the previous run: any mesh drawn fewer times than before fails, and more than
`pixels` percent of pixels changed by more than `tol` fails (defaults 0.5 and 8). The previous
run's pictures and counts live in `tools/.coverage/` (ignored by git; `ICO_COVERAGE_DIR`); a
passing item rolls its baseline forward and a failing one keeps the old, so the next run still
reports it. `seed` overwrites every baseline after a build that is accepted
(`tools/coverage_check.py`, docstring). Both tools hold a shared replay lock,
`build-host/tmp/replay.lock` or `ICO_REPLAY_LOCK`, so two runs never compete.

The script tests under `port/render/test/` run the tool or a test program and check its output:
`rd_replay_tool_list.cmake`, `rd_replay_tool_pass_dump.cmake`,
`rd_replay_tool_loss_bisect.cmake`, `rd_replay_tool_pass_split.cmake`,
`rd_replay_tool_pass_merge.cmake` and `rd_replay_tool_snap_swap.cmake` on the dump `rd_pixel` leaves behind, `rd_replay_tool_velocity.cmake` on the one `rd_velocity` leaves (and `rd_pixel`'s), `rd_replay_tool_still.cmake`, `rd_replay_tool_glow_hold.cmake`, `rd_replay_tool_save_blended.cmake` and `rd_depth_copy_dump.cmake` on committed fixtures ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)), and
`rd_fog_selftest.cmake`, which matches the `fog: depth path` line of the self-test, and
`rd_blend_selftest.cmake`, which matches the `blend: ... (self-test: ...)` line of the blend's,
and `rd_vuprepass_selftest.cmake`, which matches the `VU pre-pass: on|off (self-test ...)` line
of the pre-passes', and `rd_crack.cmake`, which matches the crack filler's `crack fill:` lines,
and `rd_vustage_ab.cmake` and `rd_vubatch_ab.cmake` over the dump corpus, and `rd_cull_ab.cmake`
over the fixtures of `test/fixtures/lists/cull.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)): the scene draws'
visibility test (`ICO_RD_CULL=frustum`, and `full` with list 0's occlusion test) against every draw
replayed (`off`) under `ICO_RD_BLEND=fixed`, `--pass-dump --stats` at Original 4:3 presented at
640x480, Enhanced 4:3 2x, Enhanced 2x at a wide dump's own aspect and once with `--aa msaa4`: every
target's PNG of both runs byte for byte the off run's, the stats line's `cull off: 0 of 0`, `cull
frustum: N of M` and `cull full: N of M (F frustum, O occluded)` with F the frustum run's N, and
draws skipped over the corpus ([CULLING.md](CULLING.md#culling)), and `rd_vis_hiz_corpus.cmake` over
the rows of `port/render/test/rd_vis_hiz_corpus.txt` (the occlusion corpus at three settings):
the occlusion test's fast collect (with `ICO_RD_CULL_HIZ_CHECK=1`) against its plain pass
(`ICO_RD_CULL_HIZ_FAST=0`) and the table, the same 26 counts, no check wrong
(`port/render/CMakeLists.txt`). The ctest `rd_replay_tool` renders `rd_pixel`'s dump with
`--present 640x480`; it requires `rd_pixel` to have run first (`FIXTURES_REQUIRED rd_dump`), as
does `rd_replay_tool_downsample`, which adds `--enhanced --resolution 2x --downsample --stats` and
passes on `present: downsample 1024x512 -> 512x256, window reduce off`, `rd_replay_tool_traffic_stats`
(`port/render/rd_perf_clock.cmake`), which passes on the `stats: traffic:` line's MB loaded, stored,
cleared and copied (each copy once) and its passes, and `rd_replay_tool_fsr1`,
which presents at `--present 960x720` with `--fsr1 --stats` and passes on `present: fsr1 512x512 ->
960x720` (the dump's 1x picture line-doubled and upscaled by FSR 1.0 to the box), and
`rd_replay_tool_jitter` (`port/render/test/rd_replay_tool_jitter.cmake`): at Original 1x and
Enhanced 2x, `--pass-dump` with `--present 640x480 --stats` without `--jitter`, with `--jitter
0,0`, with `--jitter 0.25,0.25` and with `ICO_RD_JITTER_TEST=0.25,0.25`: 0,0 every target and the
present byte for byte the run without, 0.25,0.25 SCENE and the present different, the
environment's run byte for byte the `--jitter` one, each run's `jitter` stats line read; a
`--jitter` outside -0.5..0.5 exits 1 ([RENDER.md](RENDER.md#jitter)), and
`rd_replay_tool_upscale_test`, which replays the dump at `--enhanced --resolution 3x
--upscale-test 1.5 --upscale-phases 8 --present 960x720 --stats` and passes on `upscale point:
SCENE 1024x1024 -> UPSCALED 1536x1536 (render scale 2x2, display scale 3x3)` with a marker
dispatched, none refused and a reduction remapped ([RENDER.md](RENDER.md#the-upscale-point)),
`rd_replay_tool_upscale_keep` and `rd_replay_tool_fsr3_keep` (`port/render/test/rd_replay_tool_keep.cmake`),
which replay `rd_pixel_keep.rddump` 20 times after `--prev rd_pixel_frame.rddump` under the test's
upscaler at 1.5 or FSR 3.1 Quality and pass on one dispatch and `keep frames held 20 (keep copies
20, no keep sprite 0)` with nothing refused ([DISPLAY_LAYER.md](DISPLAY_LAYER.md#keep-frames)), and
`rd_replay_tool_fsr3`, which replays the dump at `--enhanced --fsr3 quality [sharpness 0..100] --present 1280x960
--stats` under the validation layer and passes on `upscale: fsr3 ran N presents (context render WxH
-> display WxH, ..., refused 0, failed 0, ...), validation errors 0` (FSR 3.1 dispatched by the
FidelityFX upscaler; 77 only where it cannot be expected: a build without it, not Vulkan, a device
below Vulkan 1.2; a build with it on a 1.2 device that refuses it exits 1 with the reason, and
`rd_present`'s FSR 3.1 cases fail there too; [DISPLAY.md](DISPLAY.md#fsr-31-upscaling)).

### The draw pattern gate

A change can alter how a phone draws every scene without changing a picture on lavapipe: the
two-pass blend's pairs in one pass on a device without dual-source blending (issue 179, taken out
again) turned code 36's fused pairs into pairs kept apart and a Mali-G52 frame's 300 GPU draws of
its VU draws into 931 under the Mali fakes, every picture on lavapipe the same, and the phone drew
broken pictures. Nothing looked at those counts. The draw pattern gate pins them per faked device
profile, so a change of pattern on a device nobody here owns fails until its table is updated on
purpose.

`rd_draw_pattern_mali`, `rd_draw_pattern_powervr`, `rd_draw_pattern_adreno` and
`rd_draw_pattern_desktop` (`port/render/rd_draw_pattern.cmake`, script
`port/render/test/rd_draw_pattern.cmake`) replay each fixture of
`port/render/test/fixtures/lists/draw_pattern.txt` once under the profile with
`rd_replay_tool --stats --game-selftests` and compare these counts, exactly, with the profile's
table `port/render/test/draw_pattern/<profile>.txt` (a line a fixture, `COUNT=N` words): the GPU
draws and render passes, the VU draws, the GPU draws they took, those merged and alone (the draw
merge), code 36's pairs fused, kept apart and kept apart by each reason, and under one pipeline
already, the draws the two-pass blend drew twice, their VU triangles and those drawn once through
its colour pass, and the pipelines the run made. `--game-selftests` runs the game window's
start-up self-tests in its order (`rd_blend_selftest`, `rd_vuprepass_selftest`, `rd_fog_selftest`),
so a rule a self-test turns on is in force as on the device: without it the tool runs only the
crack fill's swap, the turn fold and the self-tests a variable asks for.

| profile | the fakes | the setting |
| --- | --- | --- |
| `mali` | `ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1 ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_RD_VU_RECORD=compute ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DYNAMIC=1` (issue 179's Mali-G52) | `--resolution 1x --present 1612x720` |
| `powervr` | `ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_VENDOR=0x1010 ICO_RD_VU_PREPASS=0 ICO_VK_FAKE_NO_INTERLOCK=1` (the PowerVR phone as `rd_lamps_ab` fakes it) | `--enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080` |
| `adreno` | `ICO_VK_FAKE_VENDOR=0x5143 ICO_VK_FAKE_PASS_ROW=qualcomm ICO_VK_FAKE_API=1.1 ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_VU_PLAIN=row ICO_VK_FAKE_NO_PREPASS=1 ICO_VK_FAKE_NO_INTERLOCK=1` (an Adreno on Qualcomm's own driver: the plain VU set, the pre-pass off) | `--enhanced --resolution 2x --present 1920x1080` |
| `desktop` | `ICO_RD_LOCAL_PROBE_SABOTAGE=fast ICO_VK_FAKE_NO_INTERLOCK=1` (lavapipe's own profile; the local-read probe's timing would otherwise decide) | `--enhanced --resolution 2x --present 1280x960` |

The interlock is off in every profile (the Mali's through `ICO_VK_FAKE_NO_DST`): lavapipe has it
from Mesa 25.2 and not on Mesa 25.0.7, and no reporter's phone has it, so the tables hold on both.
The fixtures: `fx-pattern-mali-frame` and `fx-pattern-mali-slow541` (issue 179's Mali-G52 frame
and opening capture with every VU texture `date_split`, so the alpha plan proves the LERP As VU
draws' alpha at most 128, as the disc's own textures did in the reporter's frame: shadow volumes,
skinned draws, the two-pass blend's pairs), `fx-mobile-164` (code 36's pairs that fuse) and
`fx-phone-2199` (the PowerVR phone's frame: fused pairs, the merge's runs). The path ran: each
run names the profile's fakes in its log and prints the game self-tests' line and every count's
stats line; where the profile runs the VU pre-pass (`mali`, `desktop`) each fixture's declared
`prepass_vertices` holds; under `mali` the two-pass blend drew some draw twice over the list. No
device: SKIP.

A count that differs fails with each count's table and run values and the sentence "the draw
pattern of profile <p> changed: if it is intended, update <file> in the same commit and name the
change in the release notes' device checklist". When the change is intended:

1. write the tables from a build of the change: `cmake --build <build dir> --target
   rd_draw_pattern_tables` (the script with `-DWRITE=1` for each profile; never run by `ctest`),
   on lavapipe;
2. read `git diff port/render/test/draw_pattern/`: every count that moved is a change of how that
   device class draws, and none of those devices is here;
3. commit the tables with the change, and put the change in the release's device checklist (the
   list of what each reporter's device should show in the next log) as new on a device nobody
   here owns: the device, the counts that moved and why, so the owner knows which reporter's next
   log and pictures answer for it before the release.

Who runs it. The four tests are in no other test's family, so a package's merge check runs them
only when its regex names them: `^(rd_draw_pattern_mali|rd_draw_pattern_powervr|rd_draw_pattern_adreno|rd_draw_pattern_desktop)$`.
A package names them when it changes a unit's default, a start-up self-test, the pipelines a
self-test makes or keeps, or any path a replayed frame draws through; whatever the packages
named, the four run before a push ([Release process](#release-process)). The count
`pipelines` is the run's, the self-tests' own included (`rd_pipeline_count`: the pipelines alive
at the stats line, so a self-test that releases its pipelines adds none and one that keeps them
adds them on every fixture of the profile alike); the other counts are the replayed frame's.
One fixture alone under one profile: the script with `-DLIST=<a file naming that fixture>` (the
table's other lines are then reported as not in the list; the fixture's own counts are compared
first), or `rd_replay_tool <dump> /dev/null --stats --game-selftests` with the profile's fakes
and settings from the table above on the dump `rd_fixture_tool expand` writes. A unit's share of
a change is read by the same run with the unit's tests' word at 0.

A table holding the word `ungenerated` fails with the command that writes it. The table's
`# device:` line is the device line of the run that wrote it; a failure on another device says
both.

## The render suite on OpenGL

`port/render/CMakeLists.txt` registers a second copy of the render tests on the OpenGL backend
(issue 126). `ico_rhi_vk` links every backend and `port/rhi/rhi_backend.c` takes
`ICO_RHI_BACKEND` from the environment as the default one, so no rebuild is needed:
`ico_rd_gl_twin(<name>)` reads the test `<name>` as registered (its command line, working
directory, skip switches and environment) and adds `<name>_gl` with

- the environment `ICO_RHI_BACKEND=opengl`, `LIBGL_ALWAYS_SOFTWARE=1` (Mesa's llvmpipe) and
  `SDL_VIDEO_DRIVER=offscreen` (the shape of `rhi_gl` in `port/rhi/CMakeLists.txt`), the
  Vulkan layer variables (`VK_ADD_LAYER_PATH`, `VK_KHRONOS_VALIDATION_*`, `ICO_VK_VALIDATION`)
  dropped and the test's own `ICO_RD_*` switches and `ASAN_OPTIONS` kept;
- exit 77 as a skip, the label `gl` besides `render`, and three times the timeout (1500 s where
  the test sets none: llvmpipe compiles the GLSL of the VU vertex shaders slower than lavapipe
  takes their SPIR-V);
- a folder of its own, `<build>/port/render/gl/` (or the test's folder under it), for the working
  directory and for every argument that was the build folder, so a `_gl` test never overwrites a
  Vulkan test's files (`rd_pixel_gl` leaves its dump in `gl/`, not where the fixture
  `rd_dump` is read).

`ctest -j1 -L gl` runs them; they exist when `ICO_RHI_OPENGL` and `ICO_SHADERS_GLSL` are on
and `ico_rhi_opengl` is linked (the configure line `render tests registered again on OpenGL`
gives the count). They are skipped (77) where the sources say a test is Vulkan-only or a
context is missing.

The 4.2 twins (`port/render/rd_gl42.cmake`): `rd_interp_gl42` and `rd_layout_gl42` take their
`_gl` twin's command and environment with `MESA_GL_VERSION_OVERRIDE=4.2`,
`MESA_GLSL_VERSION_OVERRIDE=420` and `ICO_GL_EXPECT_CONTEXT=4.2` (the backend ends the process
with exit code 3 unless it made a 4.2 context after the 4.3 request was refused), a folder
`<build>/port/render/gl42/` and no skip switch, labels `gl` and `gl42`; `rd_gl42_ab` replays the
fixtures of `lists/gl42.txt` at the driver's version and held to 4.2, every target byte for byte
([BACKENDS.md](BACKENDS.md#opengl-42)). `ctest -L gl42` runs them with `rhi_gl_gl42`,
`rhi_gl_gl42_refused` and `shaders_glsl_gl42`.

The 4.3 twins without buffer storage (`port/render/rd_gl43.cmake`):
`rd_layout_gl43_buffer_copies`, `rd_interp_gl43_buffer_copies` and `rd_fog_gl43_buffer_copies`
take their `_gl` twin's command and environment with `MESA_GL_VERSION_OVERRIDE=4.3`,
`MESA_GLSL_VERSION_OVERRIDE=430`, `ICO_GL_EXPECT_CONTEXT=4.3` and
`ICO_GL_FAKE_NO_EXT=GL_ARB_buffer_storage`, a folder `<build>/port/render/gl43/`, and must print
the line that says a buffer's copy was sent; nothing skips
([BACKENDS.md](BACKENDS.md#opengl-43-without-buffer-storage)). `ctest -L gl43` runs them with
`rhi_gl_gl43_buffer_copies`.

The OpenGL ES twins (`port/render/rd_gles.cmake`): `rd_layout_gles`, `rd_fog_gles`, `rd_tex_gles`,
`rd_interp_gles`, `rd_raw_gles`, `rd_msaa_gles` and `rd_water_gles` take the base test's command
and environment with `ICO_RHI_BACKEND=opengles` and `ICO_GL_EXPECT_CONTEXT=es3.2` on llvmpipe, a
folder `<build>/port/render/gles/` and no skip code (a 77 fails), labels `gl` and `gles`. Each
twin runs through `port/rhi/test/rhi_gles_fall_run.cmake` from the render build folder, and the
script makes its `gles` folders (`-DWD`, `-DMKDIRS`) before the command runs, so a folder removed
after the configure does not leave the twin "Not Run";
`rd_raw_gles_nodual` adds `ICO_GL_FAKE_NO_EXT=GL_EXT_blend_func_extended`,
`rd_water_gles_noview` `ICO_GL_FAKE_NO_EXT=GL_EXT_texture_view,GL_OES_texture_view`;
`rd_fog_gles_tiler` and `rd_water_gles_tiler` `ICO_GL_FAKE_VENDOR_ID=5143` (Qualcomm's tile-based
rows and class) with `ICO_GL_FAKE_INVALIDATE=clear` (every DONT_CARE store cleared to values no
picture holds) and `ICO_RHI_GL_LOCAL_READ=0`, and want both start lines (the in-place fog's
read-only pass, `rd_fog_ro.c`, is the pass whose depth and stencil are not stored);
`rd_fog_gles_tiler_local` and `rd_water_gles_tiler_local` the same with the local read and want
`local read: on` and `fog: depth path local` (no read-only pass there: the fog draws inside the
scene pass);
`rd_fog_gles_tiler_noncoherent` with `ICO_RHI_GL_LOCAL_READ=noncoherent` on llvmpipe (no
`GL_QCOM_shader_framebuffer_fetch_noncoherent`) wants the local read off naming the extension and
the fog in place;
`rd_fog_gles_edge_dispatch` the tile-based vendor without `GL_NV_read_depth`
(`ICO_GL_FAKE_NO_EXT=GL_NV_read_depth`, the phone's depth read by a draw) wants the fog's edge probe's
depth copy taken by the compute dispatch (`port/rhi/gl/gl_es_readcopy.c`, the depth copies) and its
outer-columns line, which `rd_fog_test`'s own case (o) checks;
`rd_gles_text_fix_ab` replays `lists/gles_text_fix.txt` at 3x with `rd_gles_local_ab`'s script,
the second run with `ICO_RHI_GL_TEXT_FIX=both` (the ES texts' `texelFetchOffset` and integer `mix`
rewritten, `port/rhi/gl/gl_es_fix.c`), every target byte for byte, the rewrite's line and the
crack straight self-test passing with it;
`rd_gles_refetch_ab` the same list with the fixed taps, the softening's rows, the aura's rows and
the aura's alpha asked in both runs, the second run with `ICO_GL_FAKE_FETCH_OFFSET` on
`crack_straight_22_ps`, `crack_straight_32_ps` and those entries (their constant-offset fetches
read the texel at P), and wants each self-test's failure with the texts as written, its modules
made again with the fetch rewrite (the backend's line for `crack_straight_22_ps`) and the
self-test passing with it, every target byte for byte;
`rd_gles_stencil_cut_ab` the same list with the game's self-tests and the store plan's poison,
the first run without the local read and with `ICO_RD_STENCIL_PACKED=1`, the second the default:
the stencil inside the shadow window only on OpenGL ES's local path by its self-test
(`rd_stencil_selftest.c`, the fake Qualcomm class), every target byte for byte and stencil stores
and loads left out ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-stencil-outside-the-shadow-window));
`rd_blend_selftest_gles_dual_lost` runs the blend self-test on ES with
`ICO_GL_FAKE_DUAL_LOST=sprite_ps` (every `sprite_ps` draw's second source equal to its first output)
and wants the fixed-function blend failed and the two-pass blend passing;
`rd_vuprepass_gles_loads_poisoned` runs the VU pre-pass self-test on ES with the record in render
targets (`ICO_RD_VU_RECORD=targets`) and
`ICO_GL_FAKE_INVALIDATE=clear-loads` (every DONT_CARE load cleared to values no picture holds, as a
tile-based GPU leaves the pixels no draw writes) and wants it passed with the record at play's size;
`rd_vuprepass_gles_stores` wants it passed with the record stored by the vertex shaders (the
backend's `vertex stores on OpenGL ES: on` line) and `rd_vuprepass_gles_no_stores` with the render
targets under `ICO_GL_FAKE_NO_VERTEX_STORES=1`; `rd_vuprepass_gles_stores_dropped` leaves every
store draw out with `GL_INVALID_OPERATION` raised (`ICO_GL_FAKE_STORE_DRAW_DROP=1`) and wants the
backend's store draw check naming the error, the stores failed, their record compared with the
render targets' (every stores word 0, far words counted) and the render targets passed;
`rd_vuprepass_gles_stores_strict` runs it under `ICO_GL_FAKE_VERSION_STRICT=1` (every draw of a
pipeline whose stages' `#version` lines differ refused, as the Adreno 640 does) and wants the stores
passed with every pipeline validated and none refused (it failed before the empty fragment text took
the vertex text's version);
`rd_gles_ab` replays the fixtures of `lists/gles.txt` on desktop OpenGL and on ES, every target
byte for byte, the record stored by the vertex shaders on ES and drawn into render targets on
desktop OpenGL; `rd_gles_ab_targets` does the same with ES's record in render targets
(`ICO_RD_VU_RECORD=targets`), `rd_gles_ab_record_tex` with the VU record read through a buffer
texture (`ICO_RHI_GL_RECORD_TEX=1`) and `rd_gles_ab_buffer_tex` with every replaced vertex
storage block read that way (`ICO_GL_FAKE_VERTEX_SSBO=0`, no vertex texture filled),
`rd_gles_ab_prepass_default` on OpenGL ES's own default, the VU pre-pass off (desktop OpenGL
without it too; every other OpenGL ES test forces it on, `ICO_RD_VU_PREPASS=on`);
`rd_gles_local_ab` replays `lists/gles_local.txt` on ES as a tile-based vendor without the local
read (`ICO_RHI_GL_LOCAL_READ=0`) and with it (the framebuffer fetch), every target byte for byte,
and wants the fog's depth, DATE's stencil set-up, the fx plan's reads and a held crack fill to
have read by the fetch (`ICO_RD_LATE_PASS=fill` against `0`: list 11's join left out);
`rd_gles_ab_record_check` replays `lists/gles_record.txt` with the
in-play record check every replay (`ICO_RD_RECORD_CHECK=1`) and wants every check's words the
CPU's and unchanged, its `_first` and `_again` twins (`ICO_RD_FAKE_RECORD_CHECK`) the words apart
and the change reported; `rd_record_check_vk` replays the same list on Vulkan with the check
every replay under the validation layer (a release candidate's default, which the plain build
never runs) and wants no validation error and a checked picture with every word the CPU's;
`rhi_gles_draw_clock` runs every `rhi_gl_test` cell on OpenGL ES with the draw clock at every
frame slot's turn (`ICO_GL_FAKE_DRAW_CLOCK=1`) and wants its line with the slowest draws and the
sums by fragment shader, `rhi_gles_draw_clock_passes` (with `ICO_RHI_GL_DRAW_CLOCK=flush`) the
passes' line with each pass's ops and four spans; `rd_shadow_selftest_gles_mode` runs the shadow
count's self-test on OpenGL ES without texture views (the stencil read by the texture's own mode)
and wants the one draw equal to the seven draws; `rhi_gles_tex_busy` runs every `rhi_gl_test` cell on OpenGL ES with
every texture the frames in flight used taken as busy (`ICO_GL_FAKE_TEX_BUSY=1`) and a busy
upload kept in place made to wait 200 ms (`ICO_GL_FAKE_BUSY_WAIT_MS`): the sampled texture
cell's later frames upload its second row alone and a texture with two levels its level 0 alone,
and the test wants the cells' bytes unchanged, other storages made, GPU copies, levels copied
later and none kept in place; `rhi_gles_tex_busy_off` adds `ICO_RHI_GL_TEX_RENAME=0` and wants
every busy upload kept in place with the 200 ms in its line; `rd_gles_ab_upload` does the same with `ICO_GL_FAKE_UPLOAD_TRIAL=0` (the texture
uploads' measured form from the first picture, the uploads alternating between the upload buffer and
its bytes as client memory) and wants a whole trial's line in one ES run; `rd_gles_plan` walks the ES start set on the CPU
([PIPELINES.md](PIPELINES.md#opengl-es)). `ctest -L gles` runs them with the backend's ES tests.
They exist on Linux where `ICO_RHI_OPENGL`, `ICO_RHI_OPENGL_ES` and both GLSL columns are on.

Not twinned: any test whose environment holds `ICO_VK_FAKE_*` or `ICO_VK_ATTACHMENT_READ`
(OpenGL ignores them: `*_mali`, `*_minlimits`, `*_d24s8`, `*_static`, `rd_crack_d24s8`,
`rd_crack_tiler`, `rd_crack_tiler_on`, `rd_crack_glow`, `rd_crack_aura`, `rd_blend_selftest*`, `rd_date_selftest_sabotage`,
`rd_fog_selftest_local_sabotage`; `ico_rd_gl_twin` skips these itself), the tests that start the
game or work on the replay tool's files (`rd_replay_tool*`, `rd_fog_depth_copy_dump*`,
`rd_vustage_ab`, `rd_vubatch_ab`, `rd_fades_fold_ab`, the frame gates, `coverage_corpus`; the compare below covers the dumps), and the
tests with no device (`rd_alpha_plan`, `rd_fx_frame`, `rd_vu_frac`, `rd_fades_fold`, `rd_mip`, `rd_passring`,
`rd_filter`, `rd_bisect_plan`, `rd_cache_name`, `rd_stream_audit`, `rd_local_probe_rule`, `rd_subpass_probe_rule`, `fog_lut*`, `gsb_cull*`, `texpack*`, `gltf`).
The two-pass blend copies (`*_nodual`, `ICO_RD_NO_DUAL=1`, the renderer's own switch) are
twinned, and so is `rd_cull_ab` (`rd_cull_ab_gl`: the replay tool takes `ICO_RHI_BACKEND`, so the
visibility test's byte identity is proven on both backends). The sources decide what else skips: `ctest -L gl` output lists the skipped ones.

The tolerance table is `ICO_RD_GL_TOLERANCE` (entries `<name>_gl|<VARIABLE>=<value>`, added to
that twin's environment). It may name only a test's own tolerance switch on a filtered or float
path (the presenter's bilinear blit, the fog LUT, the CRT's filtering), with the reason beside
the entry; the integer paths (DISPLAY, blend_int, UINT targets, DATE) are bit-exact. No test has
such a switch today (the tolerances are constants in the sources), so the table is empty: a `_gl`
failure is a finding to report, not a tolerance to add.

`python3 -I tools/native_frame_check.py compare` renders every dump of the list (default
`tools/native_frame_dumps.txt`, or `--dumps` / `ICO_DUMPS`) at the two gate settings with two
backends (`--a vulkan --b opengl` by default, passed to the replay tool as `--backend`; an
`opengl` run sets `LIBGL_ALWAYS_SOFTWARE=1` and `SDL_VIDEO_DRIVER=offscreen` unless set) and
prints every target that is not byte for byte equal, then one total line:

    compare vulkan against opengl: N targets: E exact, L within 1 LSB, M mismatch, S size, X not rendered
  On this machine (lavapipe against llvmpipe's OpenGL, Mesa 25.0.7, the 22 dumps of
  `tools/native_frame_dumps.txt`): 396 targets, 389 exact, 6 within 1 LSB and 1 at 2 levels, all
  seven in blurred work buffers at the Enhanced 2x setting (`AURA_WORK`, `WORK0`: 1 to 3 pixels
  of 917504 each), the filtered float paths the two drivers round their own way; every integer
  path (DISPLAY, SCENE, the UINT targets) is exact. A further difference is a bug to report.

`exact` is the same RGBA bytes, `within 1 LSB` no channel differs by more than 1 (a rounding in a
filtered path), `mismatch` a larger difference (the line gives the differing pixel count, the
largest channel difference and the box they lie in), `size` a different picture size and `not
rendered` a target one side did not write. Exit 1 on any mismatch, size or not rendered, 77 when
there is no list, dump, tool or Pillow. `--keep DIR` keeps both backends' pictures
(`DIR/vulkan/<dump>/<setting>/<target>.png`, `DIR/opengl/...`) for a closer look; without it they
are in a temporary folder named on the last line. `--backend NAME` also works on `baseline` and
`gate-a`. The dumps are machine-local and never committed, so this is a local command; CI has no
ctest for it.

## The render suite on a Vulkan 1.1 driver

`port/render/CMakeLists.txt` (the `VK11` block) registers render tests again under
`ICO_VK_FAKE_API` (issue 145; the profiles in [RHI.md](RHI.md#vulkan), variable table), each in
its own folder with the Vulkan run's expectations byte for byte, exit 77 a skip, and the label
`vk11` besides `render`:

- `ICO_VK_FAKE_API=1.1` (a stock 1.1 driver: the fence ring, `VkRenderPass` objects, no local
  read, no driver properties, no image format list), folder `<build>/port/render/vk11/`:
  `rd_pixel_vk11`, `rd_present_vk11`, `rd_crt_vk11`, `rd_debug_vk11`, `rd_raw_vk11`,
  `rd_fog_vk11`, `rd_shadow_vk11`, `rd_interp_vk11`, `rd_msaa_vk11`, `rd_perf_vk11` (its pass and
  barrier counts are `rd_perf`'s: the pass path changes no count) and `rd_mesh_vk11.1of4` to
  `rd_mesh_vk11.4of4` (the disc's models; 77 without the disc image);
- `ICO_VK_FAKE_API=1.1ext` (a 1.1 driver with the extensions: the KHR timeline semaphore and
  dynamic rendering), folder `vk11ext/`: `rd_pixel_vk11ext`, `rd_present_vk11ext`.
- `ICO_VK_FAKE_API=1.1 ICO_VK_FAKE_NO_DYNAMIC=1` (the Adreno combination: the fence ring,
  `VkRenderPass` objects and all-static pipelines, which Android forces on a tiler; the plain
  `vk11` runs still offer `VK_EXT_extended_dynamic_state`), folder `vk11s/`, the `VK11S` block:
  the same tests and shards as the first list under the names `rd_pixel_vk11s` ...
  `rd_mesh_vk11s.4of4`, expectations the Vulkan runs' byte for byte.

With `port/rhi`'s `rhi_vk_vk11` and `rhi_vk_swapchain_vk11` (the RHI cells and the window path,
swapchain recreation included, on the fence ring and the `VkRenderPass` path under validation) they
are `ctest -j1 -L vk11`. The OpenGL twins leave them out (a Vulkan fake). The real 1.1 loader and
driver are not covered here: lavapipe is a 1.3 driver held to 1.1 by the switch.

## The render suite on a Vulkan 1.0 driver

`port/render/CMakeLists.txt` (the `VK10` block) registers the same render tests as `VK11`'s first
profile under `ICO_VK_FAKE_API=1.0 ICO_VK_FAKE_NO_DYNAMIC=1` (issue 158, Android 8: the instance
created at Vulkan 1.0 with `VK_KHR_get_physical_device_properties2`, the device at 1.0 with
`VK_KHR_maintenance1` and `VK_KHR_maintenance2`, the core 1.1 entry points cleared so a core 1.1
call left unguarded stops the run, the fence ring, `VkRenderPass` objects and every pipeline state
static, as on an Android 8 phone; [RHI.md](RHI.md#vulkan), variable table), folder
`<build>/port/render/vk10/`, the Vulkan run's expectations byte for byte, exit 77 a skip, label
`vk10` besides `render`: `rd_pixel_vk10`, `rd_present_vk10`, `rd_crt_vk10`, `rd_debug_vk10`,
`rd_raw_vk10`, `rd_fog_vk10`, `rd_shadow_vk10`, `rd_interp_vk10`, `rd_msaa_vk10`, `rd_perf_vk10`
(its pass and barrier counts are `rd_perf`'s) and `rd_mesh_vk10.1of4` to `rd_mesh_vk10.4of4`.
Under `ICO_VK_FAKE_NO_D32F_ATTACHMENT=1` (the D32F depth-attachment bit hidden, an Adreno 505 on a 1.0.61
driver) the twins `rd_pixel_vk10_nod32f`, `rd_present_vk10_nod32f` and `rd_interp_vk10_nod32f` run with
the same expectations; `rd_present`'s `checkNoD32Keys` finds the effects depth's four keys (both
outputs, with and without the colour adjustment) in the reachable set exactly where
`RhiLimits.depth32Attachment` is true, and its effects-depth cells (`checkEffectsDepth`,
`checkToneDepth`) find the forced pass not drawn when it is false.
`rd_present`'s `checkReduceKey` finds the present's box average (`aa_reduce_ps`, RGBA8) in the
reachable set in both blend modes on every device, and `checkTone` the colour adjustment's box blit
(`blit_tone_ps`, both outputs).
With `port/rhi`'s `rhi_vk_vk10` and `rhi_vk_swapchain_vk10` they are `ctest -j1 -L vk10`; CI's
full `ctest` runs them. The shaders are SPIR-V 1.0 for every device (`spirv_check`'s version gate,
[SHADERS.md](SHADERS.md)), so the validation layer sees no module newer than the device. A real
1.0 loader (no `vkEnumerateInstanceVersion`) and a real 1.0 driver are not covered: lavapipe is a
1.3 driver behind a 1.4 loader, held to 1.0 by the switch.

## The render suite on Direct3D 11 (WARP)

CI's `windows` job (`.github/workflows/ci.yml`, on `windows-2022`, after `linux`) runs the
renderer's tests on the Direct3D 11 backend through WARP, Microsoft's software adapter (issue
126: on a GTX 750 Ti both start-up self-tests read back their cleared target). Nothing is built on Windows: the `linux` job's `win-x64` step copies the
programs below and `SDL3.dll` (their only import beyond the system's) into
`build-host/win-x64-warp/` (`tools/ci_d3d11_warp.sh stage`) and uploads it as the artifact
`win-x64-warp-tests`; the `windows` job downloads it and `tools/ci_d3d11_warp.sh run` (Git Bash)
runs each program with `ICO_RHI_BACKEND=d3d11` (`port/rhi/rhi_backend.c` takes the default backend
from it, as the OpenGL twins take `opengl`), `ICO_D3D11_ADAPTER=warp` and `ICO_D3D11_DEBUG=1`. A
step before it tries to add the debug layer (the optional feature `Tools.Graphics.DirectX`,
Graphics Tools); it does not gate, and the device line in each log says whether the layer was
there (`debug layer on` or `asked for, not installed`). The tests carry their own expectations,
the ones their OpenGL twins pass with, so a pass means Direct3D 11 draws what Vulkan and OpenGL
draw:

| program | how it runs | what a pass shows |
| --- | --- | --- |
| `rhi_d3d11_shader_plan_test` | as ctest's `rhi_d3d11_shader_plan` | the shader route's CPU half on Windows |
| `rhi_d3d11_test --console` | the RHI cells on WARP, again with the constant buffers mapped, the written mark's byte counts, and one upload buffer bound at t0 (from 0) and t5 (from 256 to 2560 bytes) in ten groups (more views than the backend keeps), each column exact and the submit's bytes 6656; a texture copied into a storage buffer by the backend's compute shader (section 1f: three copies, one with the buffer still bound to a pixel shader, every element where it belongs and 0xEE elsewhere, two passes reading it at t4 before and after a copy, three refusals writing nothing, 5 copies counted); the hardware section skips (no GPU on the runner), so does Vulkan; the swapchain section on a hidden SDL window | the RHI's exact-texel cells on Direct3D 11 on both constant buffer paths (the bind cache cell among them: `rhi_d3d11_bind_cache`, its pass line on both runs), a submit's upload writes cut at the written mark, every debug-layer error a failure |
| `rd_blend_selftest_test fixed` | through `rd_blend_selftest.cmake` as ctest's `rd_blend_selftest`, without its Vulkan profile line | the blend self-test passes (`fixed-function ok`) at start and after a new size |
| `rd_vuprepass_selftest_test on`, `off` | through `rd_vuprepass_selftest.cmake` as ctest's `rd_vuprepass_selftest`, `rd_vuprepass_selftest_unbatched` (`ICO_RD_VU_PREPASS_BATCH=0`) and `rd_vuprepass_selftest_sabotage` (`ICO_RD_VU_PREPASS_SABOTAGE=1`, mode `off`) | the VU vertex pre-pass on Direct3D 11: its record copied by the backend's compute shader, its pictures byte for byte as the programs' entries draw them in the batches (`vu_X_batch_pre_vs`) and one an entry (`vu_X_pre_vs`), the draw merge on beside it; a record drawn a texel off turns it off with the self-test's line (FXC's first compile of every pre-pass module) |
| `rd_fog_selftest_test inplace` | through `rd_fog_selftest.cmake`, results `inplace ok [0-2], copy not tried, buffer not tried` | the fog depth self-test passes and the probe lines are there |
| `rd_pixel_test <work>` | as ctest's `rd_pixel` | the pixel cases, and the dumps `rd_pixel_frame.rddump`, `rd_pixel_vu.rddump` and `rd_pixel_vu36.rddump` (written at Original 1x by the VU seams' S4 and S3) |
| `rd_replay_tool <dump> <png> --present 640x480 --stats --backend d3d11` | on rd_pixel's dump; its log must say `rd: VU merge: on` and never `off on Direct3D 11` (the row `rd_replay_tool_merge_on`), and have the `stats: bind cache: X pipeline, Y bind group and Z state repeats skipped` line (the row `rd_replay_tool_bind_cache`) | the replay tool replays and presents on Direct3D 11, with the draw merge on |
| `rd_vumerge_ab.cmake` | on rd_pixel's `rd_pixel_vu.rddump` (64 code-32 draws of one prelit mesh under one state), `rd_pixel_vu36.rddump` (a code-36 cut and kick pair) and `rd_pixel_frame.rddump`, as ctest's `rd_vumerge_ab_pixel`; some line must say `(N draws merged into G` with N above 0 (the row `rd_vumerge_ab_joined`) | the draw merge on Direct3D 11: every target byte for byte between `ICO_RD_VU_MERGE=0` and the merge, `merge on`, fewer GPU draws, no `rhi_d3d11 debug error` or `corruption` line in either run's output (both A/B scripts fail on one) (the 16:9 setting skips for these 4:3 frames) |
| `rd_vumerge_fallback.cmake` | on `rd_pixel_vu.rddump`, as ctest's `rd_vumerge_fallback` | the fallback on Direct3D 11: under `ICO_RD_FAKE_MERGE_FAIL=1` one faked failure line naming the merge build, one `rd: VU merge: off: the driver could not compile ... (Direct3D 11)` line, and the `--time 3` replays after it drawing what `ICO_RD_VU_MERGE=0` draws (more than the merge) |
| `rd_replay_tool <rd_pixel_vu.rddump> <png> --stats --backend d3d11` | the frame of 64 code-32 draws; its log must have the stats line `VU pre-pass on: 1 or 2 passes, ... 0 mesh and grid draws the old way` and no refused copy (the row `rd_replay_tool_vu_record`), and the backend's line `texture-to-buffer copies into storage buffers: a compute shader (cs_5_0` (the row `rd_replay_tool_vu_compute_copy`); the first replay's log `rd: VU pre-pass: on: ` (the row `rd_replay_tool_prepass_on`) | the record path in the replay tool on Direct3D 11 |
| `rd_vustage_ab.cmake` | on the same three dumps, as ctest's `rd_vustage_ab_pixel`; some line `N targets equal over 3 dumps at 2 settings` (the row `rd_vustage_ab_compared`) | the pre-pass on Direct3D 11 against the programs' own entries (`ICO_RD_VU_PREPASS=0`): every target byte for byte at Original 4:3 1x and Enhanced 4:3 2x, every VU command through the record, no debug-layer error and no refused record copy in either run |
| `rd_vu_flat0_ab.cmake` | on the same three dumps with `-DBACKEND=d3d11`, as ctest's `rd_vu_flat0_ab_pixel`; some line `rd_vu_flat0_ab (d3d11): N targets compared` with N above 0 (the row `rd_vu_flat0_ab_compared`) | the main shader's flat outputs at the provoking corner on Direct3D 11: every target byte for byte between `ICO_RD_VU_FLAT0=0` (the twins) and `=1`, merged and one draw a command, no debug-layer error (the 16:9 setting skips for 4:3 frames) |
| `rd_vufuse_ab.cmake` | on the same three dumps with `-DEXTRA=` (no phone frames), as ctest's `rd_vufuse_ab_pixel` | the fused scissor pair on Direct3D 11: every target byte for byte between `ICO_RD_VU_FUSE=0` and the fuse, the merge on in both runs (the phone and 16:9 settings skip for 4:3 frames; Enhanced 4:3 2x through the entries and the record runs) |
| `rd_present_test <work>` | as ctest's `rd_present` | the presenter's frames |
| `rd_msaa_test` | as ctest's `rd_msaa` | multisampling and its resolve |
| `rd_crt_test <work>` | as ctest's `rd_crt` | the CRT passes |
| `rd_mirror_test` | as ctest's `rd_mirror` | the mirror mode |
| `rd_tex_phases_test` | as ctest's `rd_tex_phases` | a palette's round drawn from kept textures: SCENE byte for byte that with every change uploaded |
| `rd_upload_count_test --hidden` | as ctest's `rd_upload_hidden_noprepass`, with the pre-pass | a texture that changes while no draw samples it: SCENE byte for byte that with every change uploaded, and one upload when it is drawn again |
| `rd_video_test` | as ctest's `rd_video` (the Vulkan validation count is read on the Vulkan backend only) | the movie's colour conversion against the CPU's IPU arithmetic: the `flat` and `ramp` cases, the field pass, the overlay; `flat` and `ramp` fail here when a colour constant is read unsigned (FXC and a hex literal) |
| `fiber_test guard` | as ctest's `fiber_guard` (which runs on Linux and macOS alone) | not the renderer: a game thread's stack overflow reaches a vectored handler with room to run (`EXCEPTION_STACK_OVERFLOW`, or `EXCEPTION_GUARD_PAGE` at the stack's guard page, `port/platform/fiber.h` `ICO_FIBER_GUARD_BAND`) in a pool fiber and a host fiber, each in a child process; a child that ends with `0xC0000005` ended past every handler (issue 247); a fault in `ntdll.dll` on a fiber judged unhandled (`ico_fiber_fault_unhandled`), one `IsBadReadPtr` handles left to it, and a line saying whether the unhandled filter alone ran for the first (an observation); and a fiber uses its stack down to 12 KB above the band |

Every log goes to the artifact `d3d11-warp-logs` (with `summary.md`, also the job's step summary:
the device line and each test's verdict, time and debug-layer error count). A failed test prints,
in a collapsed group, its device line (`rhi_d3d11: <adapter> (D3D11, feature level ...)`), its
first 40 debug-layer lines, its self-test lines (with `self-test failed on Direct3D 11; its last
draw: ...`, [RHI.md](RHI.md#direct3d-11)) and its last 150 lines. A test's exit 77 ("no usable
device") is a failure here, since WARP is always there, and so is a `SKIP:` line or any debug-layer
error or corruption line in a test's log, whatever its exit status (the runtime drops the call the
error names, so a program can pass its own checks while drawing less than it should); a test runs
at most 2400 s. One more row, `d3d11_shader_warnings`, fails the job when any log holds an FXC
warning line other than the `X3556` and `X4000` hints ([SHADERS.md](SHADERS.md#integer-forms)): FXC
compiles every shader at run time and the backend logs each distinct warning text once, so the gate
covers the whole shader set the suite draws.

Not run there: the variants whose environment holds a Vulkan fake (`ICO_VK_FAKE_*`,
`ICO_VK_ATTACHMENT_READ`: Direct3D 11 ignores them), the variants whose expected results name a
path Direct3D 11 has not (`rd_fog_selftest_all` and `_fallback` expect the buffer path, which the
backend reports `unsupported`; `rd_fog_selftest_local` the local read; `rd_date_selftest` the
stencil DATE; the blend's exact modes: no destination read, `rov` false), the vertex pre-pass
self-tests' plain, unmerged, tick and triangle sabotage variants (the default, unbatched and
sabotaged ones run), the tests that need the disc or the machine-local
dumps, and the rest of the render suite (a longer list is a matter of adding lines to the script;
these are the ones issue 126 needs). WARP's filtering may round a filtered path an LSB away from
lavapipe's where a test compares hashes (`rd_present`, `rd_crt`); such a failure names the check,
and the integer paths are exact on every backend. The same tests on a real card are the user's
rc check (Direct3D 11 with `ICO_D3D11_DEBUG=1` once).

## Tests that need the disc

These cache variables point the tests at the player's files ([../BUILDING.md](../BUILDING.md#tests)
has their defaults; the registrations are in `port/*/CMakeLists.txt`):

- `ICO_DISC_IMAGE`, the PAL image. Without it `vfs_disc`, `archive_disc`, `appearance_disc`,
  `fmv_fields`, `gsb_cull_stage`, `gsb_cull_sweep.*`, `texpack_disc`, `texpack_export_disc`, `df_index_disc`,
  `menu_look`, `menu_text`, `gallery`, `start_letters_disc_pal`,
  `content_table_chains`, `unused_content_audit` and the headless game runs below skip; `sndn2`, `fmv`, `shadow_spawn` and
  `rd_mesh` run only their synthetic part, and `tables_loader` reads the base ELF instead.
- `ICO_DISC_IMAGE_KOR`, the Korean image (`baserom/Ico_KOR.iso`). Without it `vfs_disc_kor`,
  `archive_disc_kor`, `archive_manifest_kor`, `menu_look_kor`, `content_table_chains_kor` and `unused_content_audit_kor` skip,
  and `gallery_kor` leaves out the disc checks, as the Japanese rows below do.
- `ICO_DISC_IMAGE_JPN`, the Japanese image (`baserom/Ico_JPN.iso`). Without it `vfs_disc_jpn`,
  `vfs_disc_jpn_bin`, `vfs_disc_jpn_cue`, `vfs_disc_jpn_chd`, `archive_disc_jpn`,
  `archive_manifest_jpn`, `menu_look_jpn`, `content_table_chains_jpn` and `unused_content_audit_jpn` skip,
  and `gallery_jpn` leaves out the disc checks.
- `ICO_DISC_IMAGE_NTSC`, `ICO_DISC_IMAGE_AUG6`, `ICO_DISC_IMAGE_JUN26` and `ICO_DISC_IMAGE_CN` (the
  North American, August 2001, June 2001 and Asian images, `baserom/Ico_USA.iso`, `Ico_AUG6.iso`,
  `Ico_JUN26.iso`, `Ico_CN.iso`): only `unused_content_audit_ntsc`, `_aug6`, `_jun26` and `_cn` use
  them here, and skip without them.
- Each of the six images above besides the PAL one also runs `start_letters_disc_<disc>` (`jpn`,
  `kor`, `ntsc`, `aug6`, `jun26`, `cn`): the start-up screen's title letters read from that disc, a
  picture or a failure that names its step (the PAL one must give the picture); each skips without
  its image.
- `ICO_BASE_ELF`, the PAL base ELF: with pyelftools, `tables_loader` and `tables_manifest` are
  built from it (`port/data/CMakeLists.txt`); `gallery` reads its tables.
- `ICO_BASE_ELF_JPN` and `ICO_DISC_IMAGE_JPN`, the Japanese base ELF and image (defaults
  `baserom/jpn/baseelf.elf`, `baserom/Ico_JPN.iso`): `tables_loader_jpn` (through the image when
  present) and `tables_manifest_jpn` (and `tables_loader_kor` and `tables_manifest_kor` with the Korean ELF), all skipped without the ELF; `menu_text_jpn`,
  `menu_look_jpn` and `gallery_jpn` (with the PAL ELF too) skip without it, `menu_text_kor`,
  `menu_look_kor` and `gallery_kor` likewise without `ICO_BASE_ELF_KOR` (default
  `baserom/kor/baseelf.elf`), and `model_viewer_jpn` / `model_viewer_kor`
  (`tools/gen_mv_region.py --region <slug> --check`, both ELFs through `gen_data_c.py`, so
  pyelftools) check the model viewer's Japanese column, which the Korean disc shares.
- `ICO_TEXPACK_DIR`, a PCSX2 pack's replacements folder: `texpack_disc`, `texpack_e2e`,
  `texpack_pack_files`.
- `ICO_BOOT_DUMP_DIR`, a start-up's frame dumps: `rd_boot_present` (local-only: it needs the nine
  consecutive frames 115 to 123 of a start-up dumped with `dump_every=1`, which no fixture holds;
  without them it skips with `SKIP: local-only validation: ... 0 of the 9 frames 115-123`);
  `ICO_BOOT_DUMP_OLD` sets `ICO_BOOT_OLD=1` for dumps whose frames 118 to 120 draw stage 1
  (`port/render/CMakeLists.txt`).

Six tests start the headless game itself, each in a fresh folder with its own `ico-pc.ini` and a
pad script, `RUN_SERIAL` and with a long timeout:
`model_viewer_headless` (`port/game/test/model_viewer_headless.cmake` with
`model_viewer_pad.txt`), `gallery_sweep` (`port/ui/test/gallery_sweep.py`, which plays through
`ICO_GALLERY_PLAY`), `credits_headless` (`port/ui/test/credits_headless.py`, with
`unlock_credits=1`), and `state_roundtrip_headless`, `state_roundtrip_headless_settings` and
`state_roundtrip_headless_back`
(`port/game/test/state_roundtrip_headless.cmake` with `state_roundtrip_pad.txt`, the `[dev]`
`state_save_at`, `state_load_at`, `state_hash_at` and `state_dump_at` keys, [CONFIG.md](CONFIG.md#dev); also
skipped on a sanitizer build, where save states are off); the two Python scripts share
`headless_common.py`, whose pad walks the boot to the title and then Settings > Extras. A worktree
configured with `-DICO_DISC_IMAGE=/nonexistent -DICO_BASE_ELF=/nonexistent` cannot start the game
in any of them (`tools/dev_build.sh`, header); the ctest exclusion used for such runs, `-E
"^(model_viewer_headless|gallery_sweep|credits_headless|rd_replay_tool|state_roundtrip_headless|state_roundtrip_headless_settings|state_roundtrip_headless_back)$"`,
also leaves out `rd_replay_tool`, whose dump comes from `rd_pixel`.

The save states' round trip is not part of any gate; run it on a build with the disc image
(`ICO_DISC_IMAGE`) after a change to save states, the registry or anything the game's memory
holds:

    tools/dev_build.sh . ico_pc -- -R state_roundtrip_headless

or, in a configured headless build folder, `ctest -R state_roundtrip_headless` (all three; they
take a few seconds each).
On a failure the message names what is missing or different and the
log (`<build>/port/game/state_roundtrip_headless_run/logs/ico-pc.log`; the settings test's two
runs are under `state_roundtrip_headless_settings_run/save` and `.../load`). The pad's ticks
assume the stage is playable by tick 400 and the pause menu up by 440 (`state_roundtrip_pad.txt`,
header comment); a `state: refused save slot 1: not on the pause menu` or `the disc is busy`
there means those ticks need moving, a hash that differs means something the game's memory
holds was not put back, or holds a host value the hash rule does not leave out yet. One word may
differ and is said so in a passing test's line (`they differ by gsbCullCutSerial alone`). The message
then names it:

    state_roundtrip_headless:
      the hashes differ: "state: hash <h1> of arena+gdata+gbss at tick 700" before the load, "..." after
      state: hash masked N pointer words, M host ids at tick 700 (...)
      state: hash masked ... (the second hash's)
      state_region_diff: <dump-700-1> (tick 700, hash <h1>) against <dump-700-2> (...)
        arena: 41943040 bytes, masked hash .. / ..: R differing range(s), B byte(s)
        gdata: ...
        gbss: ...
        the first 10 differing symbols of the game's data and bss (S in all):
          gbss <symbol> (<object file>): n byte(s) differ, the first at +0x.. (gbss+0x...): <a bytes> / <b bytes>
          ...
        the arena's first 10 differing ranges:
          arena+0x... (EE 0x...): n byte(s): <a bytes> / <b bytes>

The two dumps stay in `state_roundtrip_headless_run/states/<disc>/` for a closer look
(`tools/state_region_diff.py <a> <b> <build>/ico_pc.map --elf <build>/ico_pc --max 100`); a
symbol of the game's data names the global or, with `--elf`, the static; an arena range is an
EE address, which a heap block or a model's records hold. `tools/state_region_diff.py
--selftest` checks the tool on two made-up dumps.

## Environment switches

The variants that force GPU paths a desktop driver does not take are in
[../BUILDING.md](../BUILDING.md#tests)'s table (`ICO_RD_NO_DUAL`, `ICO_VK_FAKE_NO_DUAL`,
`ICO_VK_FAKE_D24S8`, `ICO_VK_FAKE_LIMITS=mali|min|moltenvk`, `ICO_RD_BLEND=storage|fixed`). The
switches that stand for a device (`ICO_VK_FAKE_VENDOR`, `ICO_VK_FAKE_PASS_ROW`,
`ICO_VK_FAKE_ADRENO`, `ICO_VK_FAKE_SERIAL`, `ICO_VK_FAKE_NO_PREPASS`,
`ICO_RD_VU_COMPACT_ARM`, `ICO_VK_FAKE_LIMITS=moltenvk`) fake one choice or one identity field of
the device table, each with the scope it had before the table; the rows they stand for, and the
proof that the table gives every device what the old rules gave (`rhi_device_table_equiv`), are in
[DEVICE_TABLE.md](DEVICE_TABLE.md#the-tests-fakes). The platform's device rules (the free-memory
floor's driver class, the present fallback's drivers, the Android build's stock driver hint) have
no fake: `memory_floor_test` and `present_fallback_test` hand their predicates the ids and texts. The other
switches the tests and their registrations use:

| variable | read in | effect |
| --- | --- | --- |
| `ICO_VK_FAKE_NO_DST`, `ICO_DX_FAKE_NO_DST` | `vk_device.c`, `d3d12_device.c` | a device that cannot read the pixel it draws over |
| `ICO_DX_FAKE_NO_TIMESTAMPS` | `d3d12_cmd.c` | D3D12 without GPU timestamps (the `no GPU timestamps` log text) |
| `ICO_VK_FAKE_NO_MSAA` | `vk_device.c` | single sampling only |
| `ICO_GL_COMPILE_TEST_HOLD=<shader>:busy\|blocked\|file:<ms>[,...]` | `gl_compile.c` | an OpenGL compile thread holds that shader's compile (up to four, comma-separated) for the time before the driver's, on the CPU (busy) or asleep (blocked; file: while the file `ICO_GL_COMPILE_TEST_HOLD_FILE` names is there): the compile limit's progress rule and an abandoned compile's end (`rhi_gl_compile_hold_busy`, `rhi_gl_compile_hold_blocked`, `rhi_gl_compile_hold_later`, `rhi_gl_compile_hold_others`, and the window build's `gl_compile_hold_busy`, `gl_compile_hold_blocked`; [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md)) |
| `ICO_VK_FAKE_NO_INTERLOCK` | `vk_device.c` | the fragment shader interlock off, the attachment read kept (the `rd_blend_selftest*` ctests: lavapipe has the interlock from Mesa 25.2, their expectations are a device without it) |
| `ICO_VK_FAKE_LIMITS=moltenvk` | `vk_device.c` | MoltenVK: `RhiLimits.moltenvk` set, no attachment read, the interlock the device's own (`rd_blend_selftest_moltenvk_storage`: `ICO_RD_BLEND=storage` keeps the interlock; run without `ICO_VK_FAKE_NO_INTERLOCK`; it skips on a device without the interlock, as Mesa before 25.2's lavapipe) |
| `ICO_VK_FAKE_PASS_ROW=qualcomm` | `vk_device_table.c` (once, at the pick: the device table's fakes, [DEVICE_TABLE.md](DEVICE_TABLE.md#the-tests-fakes)) | the device on Qualcomm's driver row alone (`rhi_pass_row.h` `rhi_vk_pass_row_qualcomm`, issue 123): its passes `VkRenderPass` objects, `RhiLimits.passObjectsRow` set, nothing else of Qualcomm's driver faked (`rhi_vk_qcom_passes`, `_off`, `rd_pass_objects_ab`) |
| `ICO_VK_FAKE_SERIAL` | `vk_device_table.c` (once, at the pick) | 1 takes the rule of one compile at a time (one compile thread, the lock around module and pipeline creation; a PowerVR B-Series driver's, issue 188) on any device (`rhi_vk_serial`) |
| `ICO_VK_FAKE_ADRENO` | `vk_device_table.c` (once, at the pick) | Qualcomm's Adreno driver: the attachment read not offered (`rd_blend_selftest_adreno`) |
| `ICO_VK_ATTACHMENT_READ` | `vk_device.c` | 1 offers the attachment read under `ICO_VK_FAKE_ADRENO` too (`rd_blend_selftest_adreno_forced`) |
| `ICO_VK_VALIDATION` | `vk_device.c` | the validation layer; the render and RHI tests set it with `VK_ADD_LAYER_PATH` when the layer is in the toolchain |
| `ICO_VK_GLOBAL_BARRIERS` | `vk_cmd.c` | a global barrier before every pass instead of hazard tracking, for A/B runs |
| `ICO_VK_DEPTH_ALWAYS` | `vk_cmd.c`, `vk_pipeline.c` | 1: every depth test passes; the occlusion measurement's run without the depth (`tools/occlusion_corpus.py`, `rhi_vk`'s occlusion cell; [CULLING.md](CULLING.md#culling)) |
| `ICO_RD_FOG_PATH` | `rd_fog_path.c`, `rd_profile.c` | `local` (the profile's `fogLocal` on where the device has local read), `inplace`, `copy` or `buffer` forces the fog's depth path; `test` makes the self-test try every path (`rd_fog_local`, `rd_fog_selftest_local`) |
| `ICO_RD_DATE_PATH` | `rd_profile.c`, `rd_date_selftest.c` | `stencil` DATE through the stencil bit wherever the device has local read, kept whatever the self-test finds; `snapshot` the R8 snapshot (`rd_date_selftest`) |
| `ICO_RD_BLUR_FOLD` | `rd_profile.c` | 1 folds the staticBlur pairs (`fx_blur2_ps`) on any device, 0 never (the A/B of the replay tool's `--pass-dump`) |
| `ICO_RD_DEPTH_COPY` | `rd_fog_path.c` | 0 samples the depth in place, 1 copies it |
| `ICO_RD_LOCAL_PROBE` | `rd_profile.c`, `rd_local_probe.c` | in a headless run (no window), 1 the game's desktop local reads and their start-up probe where the self-tests run, 0 the local reads without the probe; unset there, the desktop class keeps the snapshots (`rd_local_probe_kept`, `rd_local_probe_off`) |
| `ICO_RD_WATER_SCALE` | `rd_core.c` (`rd_init`, `g_rd.waterPs2`) | `0`: the render-to-texture blocks that are not scene-sized (the reflections in water, the queen barrier's copy) at their GS size at every scale, the retired Water reflections row's Original byte for byte (`rd_replay_tool_ripple_436_ps2`, `rd_replay_tool_ripple_436_1x_ps2`; the replay tool's `--water-ps2` sets it, for a dump made under Original); unset or anything else: the port's rule, the blocks at the scene's scale (the row's Sharp; [RENDER_POST.md](RENDER_WATER.md#water-and-render-to-texture-blocks)); no config key |
| `ICO_RD_BLOCK_CLAMP` | `rd_water.c` (`rd__block_keeps_repeat`) | `1`: the tests' sabotage of issue 106's fix: no block read kept on REPEAT, every read of a render-to-texture block clamped under an open border as before the fix (logged once: `water: ICO_RD_BLOCK_CLAMP=1 (the tests' sabotage) ...`), so the water tests show their picture would see the defect (`rd_replay_tool_ripple`, `rd_replay_tool_ripple_436` and `_436_1x`: a second replay under it must draw a different picture); unset or anything else: the fix; no config key |
| `ICO_RD_LOCAL_PROBE_SABOTAGE` | `rd_local_probe.c` | `slow` counts the local reads' probe time 4 times (turned off), `fast` a quarter (kept) (`rd_local_probe_off`, `rd_local_probe_kept`) |
| `ICO_RD_SUBPASS_PROBE_SABOTAGE` | `rd_subpass_probe.c` | `slow` counts the subpass read's probe time of the read 4 times (refused), `fast` a quarter (kept), `plain` the shaped plain pass's 4 times (refused), `end` ends the process with exit 86 right after DATE's self-test, as a GPU hang inside the probe would (the mark `probing` left) (`rd_subpass_probe_refused`, `_kept`, `_plain`, `_end`) |
| `ICO_VK_SUBPASS_PROBE_CLASS` | `vk_device.c` (`rhi_subpass_verdict.h`) | 1 runs the subpass read's probe on a class off by default this release (Arm's, Qualcomm's, lavapipe's), 0 keeps it off on any class: `rhi_vk_subpass_verdict`, `rd_subpass_probe_*` (under the Arm fakes) |
| `ICO_TEST_EXIT_INFO` | `exit_info.c` (off Android only) | a file holding Android's exit records as `IcoActivity.exitRecords` answers (`exit_info.h`'s record text): the start reads it as the system's records (`exit_info`); unset or empty, the system keeps none |
| `ICO_TEST_PROBE` | `diag_test.c` | the `actlossnext` child marks the subpass read's probe as running (`ico_diag_set_probe`) before its loss: the next start counts no loss step (`diag`) |
| `ICO_VK_SUBPASS_VERDICT` | `vk_device.c` (`rhi_subpass_verdict.h`) | the subpass read's verdict file for a run without the game's pipeline cache file (the tools and tests decide nothing without one): `rhi_vk_subpass_verdict`, `rd_subpass_probe_*` ([RHI.md](RHI.md#the-subpass-reads-probe)) |
| `ICO_RD_FOG_SABOTAGE` | `rd_fog_path.c` | makes named paths fail the self-test (`rd_fog_selftest_fallback`; `local`: `rd_fog_selftest_local_sabotage`) |
| `ICO_RD_FOG_ERROR` | `rd_fog_path.c` | while it is set, the named path's replay in the fog self-test counts as failed (not as wrong): `rd_display_checks` |
| `ICO_RD_SHADOW_ONE` | `rd_profile.c` | 0: the shadow count's seven stencil-tested draws (and the box reduction above 1x) instead of the one draw ([dev] `shadow_one`); 1 the one draw where the backend has the stencil view, kept whatever the self-test finds |
| `ICO_RD_SHADOW_BSPLINE` | `rd_profile.c` | 1: the shadow composites above 1x through the cubic B-spline instead of one bilinear tap ([dev] `shadow_bspline`; `rd_fx_plan.c` `rd__sprite_above1x`); `rd_shadow_test` flips `RdProfile.shadowBspline` itself |
| `ICO_RD_SHADOW_FINE` | `rd_shadowres.c` | `0`: the shadow's levels at the PS2's sizes at every scale (the PS2-size chain's picture above 1x, byte for byte the release before's: the A/B's other half, `rd_shadow_fine_ab`, and the tests whose expectations are that chain, pinned in `rd_shadowres.cmake`); `force`: the levels at the scene's scale at 1x too (S 1 on both axes: the GS's own step, the tent the identity; `rd_shadow_fine_ab`'s `force`); `uncap`: the rule with the cap of 3 lifted, the levels at the scene's scale above it too (the rc bench's priced candidate's switch, never a default; `rd_shadow_uncap_ab`); unset or anything else: the rule, the levels at the scene's scale wherever it is above 1 on an axis ([RENDER_POST.md](RENDER_POST.md#the-shadows-levels-above-1x)) |
| `ICO_RD_SHADOW_COUNT_FORM` | `rd_shadow_count.c` | `stencil`, `full` or `seven`: above 1x the shadow's full-size count in that form for the run (the first level's step from the stencil, the full-size pass, the seven stencil-tested draws), no check and no trial; unset or anything else: the full-size pass until the check at the first shadowed scene passes, then each device times the three and keeps the stencil step unless another is cheaper by the margin (`rd_shadow_fine_ab` check 9, [WORK_BUFFERS.md](WORK_BUFFERS.md#the-count-from-the-stencil)) |
| `ICO_RD_SHADOW_COUNT_SABOTAGE` | `rd_shadow_count.c` | `1`: the first level's step from the stencil reads an empty box (every texel 0), so the check at the first shadowed scene finds it different and keeps the full-size pass for the run (`rd_shadow_count_check_sabotage`) |
| `ICO_RD_SHADOW_COUNT_TOUCH` | `rd_shadow_one.c` | `1`: the depth touched (a transition to DEPTH_READ) right before each first level's step from the stencil, so the guard draws the full-size pass after all (`rd_shadow_fine_ab`'s guard run) |
| `ICO_RD_SHADOW_FINE_CUTS` | `rd_shadowres.c` | `0`: the shadow's levels at the scene's scale drawn whole, nine passes over every texel (no box, no empty-area skip, the tent in two passes), the other half of `rd_shadow_fine_ab`'s cuts A/B; unset or anything else: the cuts ([RENDER_POST.md](RENDER_POST.md#the-shadows-levels-above-1x)) |
| `ICO_RD_SHADOW_FINE_SKIP` | `rd_shadowres.c` | `1` with `ICO_RD_SHADOW_FINE_TENT=1`: the shadow levels' tent above 1x in one pass with its empty skip (each level's mask of 8 x 8 cells, then the tent that returns 0 where every cell it reads is 0), `rd_shadow_skip_ab`'s skip arm; unset or anything else: no skip, the default ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-levels-tent-the-empty-skip-and-two-passes)) |
| `ICO_RD_SHADOW_FINE_SKIP_SABOTAGE` | `rd_shadowres.c` | `1`: with the empty skip every mask cleared to 0 instead of drawn, so every tent with the skip returns 0 (`rd_shadow_skip_sabotage` must see a PNG differ) |
| `ICO_RD_SHADOW_FINE_STEP` | `rd_shadowres.c` | `hoist`: the shadow levels' first step above 1x with each column's weight and index once a texel (`shadowres_step_hoist_ps`, the same bytes), `rd_shadow_skip_ab`'s hoist arm; unset or anything else: the step as it is, the default ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-first-steps-columns-once)) |
| `ICO_RD_SHADOW_FINE_TENT` | `rd_shadowres.c` | `1`: the shadow levels' tent above 1x in one pass under the cuts (`shadowres_tent2_ps`), `rd_shadow_skip_ab`'s one arm and `rd_shadow_fine_ab`'s check 3b; unset or anything else: two passes (across, then down, each over its box), the default |
| `ICO_RD_SHADOW_SABOTAGE` | `rd_shadow_one.c`, `rd_shadow_selftest.c` | 1: the one draw's table is wrong at m = 1, so the shadow count's self-test fails and the seven draws resolve the count (`rd_shadow_selftest_sabotage`) |
| `ICO_RD_DATE_SABOTAGE` | `rd_replay_tiler.c`, `rd_date_selftest.c` | 1: DATE's setup writes 0 into the stencil bit where the alpha's MSB is 1, so the self-test fails (`rd_date_selftest_sabotage`) |
| `ICO_RD_BLEND_SABOTAGE` | `rd_blend_selftest.c` | makes named blend modes read white in the blend's self-test (`rd_blend_selftest_sabotage*`); set, `rd_vuprepass_selftest_test` runs the blend's self-test first as the game does (`rd_vuprepass_selftest_nodiscard_fallback`: `fixed`, the two-pass fallback on a device with dual-source blending) |
| `ICO_RD_VU_PREPASS_SABOTAGE` | `rd_vuprepass_selftest.c`, `rd_replay_vu.c` | 1: the pre-passes' self-test draws its first command's vertex records a texel off; `tri`: its triangles' slot A a slot off; `ticks`: the tick stage's tick 1 at tick 0's camera; `stale`: the record's copies left out from the self-test's second replay on (only its later replays can see it); each fails it and the pre-pass is turned off (`rd_vuprepass_selftest_sabotage`, `_sabotage_tri`, `_ticks`, `_sabotage_straddle`, `_mali_sabotage_straddle`) |
| `ICO_RD_VU_PLAIN` | `rd_pipeline.c` | 1: every VU draw with the VU vertex shaders' plain variants, as on a device of the table (its `adreno-740-qualcomm` row); the replay tool's pictures at a wide aspect then show the plain-only picture ([RENDER.md](PIPELINES.md#the-fallback-entries)); `row`: the same with the drops as that row and Turnip keep them (`g_rd.vuNoBeside`: no side bands, the skinned draws' drops kept, the static meshes and grids by the camera rule; `rd_plain_camera_ab`) |
| `ICO_RD_VU_EXTENDED` | `rd_pipeline.c` | 1: the extended variants whatever the device table or `ICO_RD_VU_PLAIN` says |
| `ICO_RD_VU_SET` | `rd_pipeline.c` | `plain` or `extended`: as `ICO_RD_VU_PLAIN=1` or `ICO_RD_VU_EXTENDED=1` (`[dev] vu_set`); `auto` or unset: the device table's |
| `ICO_RD_VU_BONES` | `rd_pipeline.c` | `ring`: the cluster entries' ring builds in place of their plain variants (the bones through t5; the plain set only), `cbuffer` or unset: VuBoneCB (`[dev] vu_bones`, issue 123's ladder; [VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#the-ladder)); `ICO_RD_VU_BONES_BY` the mark the start line repeats |
| `ICO_RD_SHEET_SHADER` | `rd_core.c` | 1: the menus' sheet text through `font_sheet_ps` at every scale, no bake (`[dev] sheet_shader = true`; the bake's A/B) |
| `ICO_RD_ACQUIRE_AHEAD` | `rd_thread.c` | 0: with the render thread submitting (Direct3D 11), the next picture's wait for room in the present queue stays in its acquire, inside its reads (`[dev] acquire_ahead = false`; the display's wait ahead's A/B) |
| `ICO_RD_PASS_AREA` | `rd_pass_area.c` | 1: a render pass on SCENE whose draws are all 2D with a known place takes the render area of the tiles they touch, 0: every pass its whole target, `auto` or unset: the profile's (on on a tile-based GPU; `[dev] pass_area`; `rd_pass_area_ab`, `rd_state` `testPassArea`) |
| `ICO_RD_CLEAR_CARRY` | `rd_pass_cut.c` | 1: a pending clear carried past a source's barrier into the next pass on its target, 0: flushed as before, `auto` or unset: the profile's (on on a tile-based GPU; `[dev] clear_carry`; `rd_pass_cut_ab`, `rd_pass_cut`) |
| `ICO_RD_CLEAR_SKIP` | `rd_pass_cut.c` | 1: a clear of AURA_WORK or AURA_TAP whose only reader is a constant read not drawn (drawn later where read), 0: drawn, `auto` or unset: the profile's (on on a tile-based GPU; `[dev] clear_skip`; `rd_pass_cut_ab`, `rd_pass_cut`) |
| `ICO_RD_CLEAR_DUE` | `rd_pass_cut.c`, `rd_clear_due.c` | 1: the clear skip's lazy clear pended before the replay's first touch without the self-test, 0: drawn at the replay's start; `check`: asked, its start-up self-test deciding (run by `rd_pass_cut` 2c; the default in every build); `sabotage`: asked, the self-test's on arm drops the pended clear, so it must refuse; unset: asked, the self-test deciding, in a release and a release candidate alike (no setting; `rd_pass_cut`, `rd_pass_cut_repeat_ab`, `rd_pass_cut_syncval_*`; [WORK_BUFFERS.md](WORK_BUFFERS.md)) |
| `ICO_RD_GLOW_LIGHT` | `rd_glow_light.c` | 0: the glow's chain drawn whole at every scale (the light plan off; `rd_glow_light_ab`'s baseline, the runs of `rd_glow_cheap_ab`, whose cuts and mask fold need the chain drawn, and those of `rd_crack_late_ab`, whose goldens were made with the chain drawn whole); unset or 1: the plan, the default on every device (no config key; [RENDER_POST.md](RENDER_POST.md#the-glow-where-it-adds-light)) |
| `ICO_RD_LAST_STORE` | `rd_pass_cut.c` | 1: the depth store of the pass holding its last touch dropped where the walk keeps that pass open to the touch, 0: stored, `auto` or unset: the profile's (on on a tile-based GPU; `[dev] last_store`; `rd_pass_cut_ab`, `rd_pass_cut`) |
| `ICO_RD_SHADOW_TILE` | `rd_shadow_tile.c` | 0: the shadow composites drawn whole, 1: over the GPU tile mask whatever the class and the self-test (DATE through the stencil bit still needed), unset: off (`RD_SHADOW_TILE_DEFAULT` 0 in rd_shadow_tile.c: no keys, no self-test; no setting: `rd_shadow_tile_ab`, `rd_shadow_tile`) |
| `ICO_RD_SHADOW_BOX` | `rd_shadow_box.c` | 0: the shadow count's one draw and the shadow composites drawn whole, 1 or unset: over the volumes' box (no setting: `rd_shadow_box_ab`) |
| `ICO_RD_COUNT_STRAIGHT` | `rd_count_straight.c` | 0: the shadow count at its GS size by `shadow_count_ps`; 1: by `shadow_count_straight3_ps` to `_6_ps` where the gate takes the DrawCB, behind the self-test; `sabotage`: the self-test's window arm with the box's rows a sixteenth taller, so it must refuse; unset: on in a release and a release candidate (`RD_COUNT_STRAIGHT_DEFAULT`; no setting: `rd_count_straight_ab`, `rd_count_straight_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-count-by-a-fixed-window)) |
| `ICO_RD_DEPTH_ALONE` | `rd_depth_alone.c` | 0: a depth copied for a pass to sample takes both aspects; 1: the depth aspect alone (`RHI_TEX_DEPTH_ALONE`) under Vulkan, behind the self-test; `sabotage`: the self-test's depth-alone copy from one column to the right, so it must refuse; unset: on in every build behind the self-test (`RD_DEPTH_ALONE_DEFAULT`; no setting: `rd_release_on_default`, `rd_depth_alone_ab`, `rd_depth_alone_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-depth-copied-without-its-stencil)) |
| `ICO_RD_SNAP_TILE` | `rd_snap_tile.c` | 0: the shadow composites under DATE by the snapshot drawn whole; 1: over the live tiles of their level's mask (the stencil's bit 7 marked under the live texels' quads, tested before the composite's entry) under Vulkan, behind the self-test; `sabotage`: the self-test's quads half the mask away from their blocks, so it must refuse; unset: on in a release candidate (`RD_SNAP_TILE_DEFAULT`; no setting: `rd_snap_tile`, `rd_snap_tile_selftest`, `rd_snap_tile_sabotage`, `rd_snap_tile_ab`, `rd_snap_tile_ab_sabotage`; [RENDER_POST.md](RENDER_POST.md#the-shadow-tiles-on-the-snapshot-path)) |
| `ICO_RD_SHADOW_RECTS` | `rd_shadow_rects.c` | 0: the shadow count and composites over the volumes' box; 1: once a rectangle of the volumes' own boxes (at most 8 disjoint bands, scissored draws of the same vertices), behind the self-test; `sabotage`: each composite's largest rectangle left out, so the self-test must refuse; unset: on in every build behind the self-test (`RD_SHADOW_RECTS_DEFAULT`); no setting: `rd_release_on_default`, `rd_shadow_rects`, `rd_shadow_rects_selftest`, `rd_shadow_rects_selftest_stencil`, `rd_shadow_rects_sabotage`, `rd_shadow_rects_ab`, `rd_shadow_rects_ab_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadows-over-the-volumes-rectangles) |
| `ICO_RD_DATE_AREA` | `rd_date_area.c` | 0: the DATE snapshot's pass over the whole snapshot, its colour loaded; 1: over the texels it takes alone, not loaded, under Vulkan, behind the self-test; `sabotage`: the self-test's area one texel right, so it must refuse; unset: on in every build behind the self-test (`RD_DATE_AREA_DEFAULT`); no setting: `rd_release_on_default`, `rd_date_area`, `rd_date_area_selftest`, `rd_date_area_sabotage`, `rd_date_area_ab`, `rd_date_area_ab_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-date-snapshots-pass-over-its-area) |
| `ICO_RD_SHEET_HALF` | `rd_sheet_half.c` | 0: lists 4-6's sheets drawn into SCENE as before; 1: the lerp and add sheets after the fog drawn into a target at half SCENE's size each way and composited onto SCENE, under Vulkan, behind the self-test; `sabotage`: the self-test's composite read one reduced texel right, so it must refuse; unset: off in every build (`RD_SHEET_HALF_DEFAULT` 0: its picture is not within 2 levels); no setting: `rd_sheet_half`, `rd_sheet_half_selftest`, `rd_sheet_half_sabotage`, `rd_sheet_half_ab`, `rd_sheet_half_ab_sabotage` |
| `ICO_RD_L11_NODEPTH` | `rd_tail_depth.c` | 0: list 11 keeps SCENE's depth attached while the depth is read after the replay; 1 (or unset): drawn in a pass of its own, without the depth where no draw of the list tests or writes it (textured draws at a fractional scale where the start-up check passed), with it read-only where a draw only tests it, under the tail depth unit; `sabotage`: a list whose draws write the depth taken without it, and the check's second arm another dim (no setting: `rd_tail_depth`, `rd_l11_pass`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-last-step-without-scenes-dead-depth)) |
| `ICO_RD_TAIL_DEPTH` | `rd_tail_depth.c` | 0: lists 10 to 12's screen draws on SCENE keep its depth attached and their Z writes; 1: from SCENE depth's last read on, their dead Z writes left out and, where every such draw allows it, the depth left off, behind the self-test; `writes`: the writes alone, the depth attached; `sabotage`: the self-test's bars at FIX 0x7F without the depth, so it must refuse; unset: on in every build behind the self-test (`RD_TAIL_DEPTH_DEFAULT`; no setting: `rd_release_on_default`, `rd_tail_depth_ab`, `rd_tail_depth_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-last-step-without-scenes-dead-depth)) |
| `ICO_RD_GLOW_BOX` | `rd_glow_box.c` | 0: the glow's WORK2 into WORK0 above 1x in one pass; 1: in two, its rows into a ROWBOX of its own then WORK0's sum of them (`rd_aura_box.c`'s passes); `sabotage`: the rows pass one GS texel of U on, so the pictures must change; unset: on in a release and a release candidate (`RD_GLOW_BOX_DEFAULT`; no setting: `rd_glow_box_ab`, `rd_glow_box_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-glows-reduction-in-two-passes)) |
| `ICO_RD_GLOW_BAND` | `rd_glow_band.c` | 0: the glow's rows pass into ROWBOX over every row of WORK2; 1: in a lamps picture over the lamps' rows alone, ROWBOX cleared to 0 first, behind the self-test; `sabotage`: the self-test's band one row short, so it must refuse; unset: on in a release and a release candidate (`RD_GLOW_BAND_DEFAULT`; no setting: `rd_glow_band_ab`, `rd_glow_band_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-glows-rows-over-the-lamps-band)) |
| `ICO_RD_GLOW_ROWS` | `rd_glow_rows.c` | 0: the glow's paste onto SCENE over the whole of its pass; 1: in a lamps picture its pass begun over the rows its glow can reach (the lamps' rows of WORK2 carried through the reduction, the blur's taps, the eye blur and the paste on the CPU; the pass area's, where the pass area is on); `sabotage`: the bound's first half dropped, so the picture must differ; unset: on (`RD_GLOW_ROWS_DEFAULT`; no setting: `rd_glow_rows`, `rd_glow_rows_ab`, `rd_glow_rows_sabotage`; [RENDER_PERF_3.md](RENDER_PERF_3.md#the-glows-paste-over-its-rows)) |
| `ICO_RD_RO_STENCIL` | `rd_ro_stencil.c` | 0: SCENE's read-only pass after the shadow break loads its stencil (as before); 1: where the device has the load op NONE and the depth's shadow window is closed (the count read), that pass neither loads nor stores its stencil (`LOAD_OP_NONE`, `STORE_OP_NONE`); `sabotage`: a live window's stencil untouched too (the unit test's twin); `layout`: the form for a device without the load op forced where the device has it (the pass in `DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL`, the stencil's load `DONT_CARE`); unset: on, the load op NONE where the device has it, else the layout where it has Vulkan 1.1 or `VK_KHR_maintenance2` (no setting: `rd_ro_stencil`, `rd_ro_stencil_ab`; [RENDER_PERF_3.md](RENDER_PERF_3.md#the-shadow-breaks-stencil)) |
| `ICO_RD_GLOW_BOX` | `rd_glow_box.c` | 0: the glow's WORK2 into WORK0 above 1x in one pass; 1: in two, its rows into a ROWBOX of its own then WORK0's sum of them (`rd_aura_box.c`'s passes); `sabotage`: the rows pass one GS texel of U on, so the pictures must change; `checksabotage`: the same in its start-up check's rows pass alone, so the check fails and the unit stays off; unset: on in a release candidate once its start-up check passed (`RD_GLOW_BOX_DEFAULT`; no setting: `rd_glow_box_ab`, `rd_glow_box_sabotage`, `rd_glow_box_checksabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-glows-reduction-in-two-passes)) |
| `ICO_RD_GLOW_BAND` | `rd_glow_band.c` | 0: the glow's rows pass into ROWBOX over every row of WORK2; 1: in a lamps picture over the lamps' rows alone, ROWBOX cleared to 0 first, behind the self-test; `sabotage`: the self-test's band one row short, so it must refuse; unset: on in a release candidate (`RD_GLOW_BAND_DEFAULT`; no setting: `rd_glow_band_ab`, `rd_glow_band_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-glows-rows-over-the-lamps-band)) |
| `ICO_RD_SHADOW_CLIP` | `rd_shadow_box.c` | 0: the shadow count's box from the volumes' vertices; 1: from their triangles clipped to the picture; `sabotage`: clipped, then the box cut at the target's middle column, so the pictures must change; unset: on in a release candidate (`RD_SB_CLIP_DEFAULT`; no setting: `rd_shadow_clip_ab`, `rd_shadow_clip_sabotage`; [WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadows-over-the-volumes-box)) |
| `ICO_RD_NO_VOLUME` | `rd_no_volume.c` | 0: a shadow window with no volume drawn as before (the count's, the levels' and list 3's passes), 1: SCENE's pass kept open and the count and levels written as zero clears whatever the class (the scan's and DATE's conditions still hold), unset: off (`RD_NO_VOLUME_DEFAULT` 0: the PowerVR phone flickered with it on; with the constant 1 the PowerVR class and MoltenVK under Vulkan; no setting: `rd_no_volume_ab`, `rd_no_volume`; [RENDER_POST.md](RENDER_POST.md#a-shadow-window-with-no-volume)) |
| `ICO_RD_NO_VOLUME_BREAK` | `rd_no_volume.c` | 1: a shadow window with no volume taken with SCENE's pass ended at the resolve as before, the reset and the merged stencil store as before, no count, level or composite drawn, the count and levels written as zero clears (none for a target that holds the last replay's zero) whatever the class (the scan's and DATE's conditions still hold; it goes before `ICO_RD_NO_VOLUME`), 0: off; unset: `RD_NO_VOLUME_BREAK_DEFAULT` 1, on the PowerVR D-Series DXT-48-1536 only (the rest of the PowerVR class and MoltenVK off by default; no setting: `rd_no_volume_break_ab`; [RENDER_POST.md](RENDER_POST.md#a-shadow-window-with-no-volume)) |
| `ICO_RD_PACE_GPU` | `rd_pace_gpu_live.c` | 1: with pictures as made the moment drawn is the predicted GPU end less the mean latency; 0 or unset: computed and reported, not drawn (`RD_PACE_GPU_DEFAULT` 0; no setting; [DISPLAY.md](DISPLAY.md#interpolation-between-ticks)) |
| `ICO_RD_AS_MADE_TIMER` | `rd_as_made_timer.c` | 1: with pictures as made the moment drawn otherwise (where the screen's rule does not place a picture) is the own timer's (over `ICO_RD_PACE_GPU`) on every platform; 0: computed and reported, not drawn; unset: `RD_AS_MADE_TIMER_DEFAULT` 1, drawn on Android only (`rd_as_made_timer_decide`; no setting) |
| `ICO_RD_PACE_SCREEN` | `rd_pace_screen_live.c` | 1: with pictures as made the moment drawn is the screen's predicted refresh where it can predict (over `ICO_RD_AS_MADE_TIMER` and `ICO_RD_PACE_GPU`; where it cannot, theirs) on every platform; 0: computed and reported, not drawn; unset: `RD_PACE_SCREEN_DEFAULT` 1, drawn on Android only (`rd_pace_screen_decide`; no setting; [DISPLAY.md](DISPLAY.md#interpolation-between-ticks)) |
| `ICO_RD_PACE_EVEN` | `rd_pace_even_live.c` | 1: with pictures as made on a display that gives its times back, the even cadence: every picture shown for the same whole number of refreshes, the window's pacer holding each hand-over, the content the screen's rule's for that refresh (it lowers the pictures a second); 0 or unset: off (`RD_PACE_EVEN_DEFAULT` 0: three phone release candidates did not land pictures on their refresh; off, nothing of it runs; no setting; [DISPLAY.md](DISPLAY.md#interpolation-between-ticks)) |
| `ICO_RD_TURN_FOLD` | `rd_turn_fold.c` | 1: on a pre-rotated swapchain (or the headless twin, `ICO_VK_FAKE_TRANSFORM`) a present that draws the box blit alone, one texel a pixel, draws it turned into the image and no turn pass, once its start-up self-test passed; 0 or unset: the turn pass (`RD_TURN_FOLD_DEFAULT` 0: the user decides after a phone rc; no setting: `rd_turn_fold_ab`; [RENDER_POST.md](RENDER_POST.md#the-turn-in-the-presents-blit-off-by-default-until-a-phone-rc)) |
| `ICO_RD_PASTE_SPEC` | `rd_paste_spec.c` | 0: the glow's paste (every premultiplied add of the fx plan) drawn by `fx_frame_ps`; 1: by `fx_paste_ps` where its gate takes the DrawCB, whatever `RD_PASTE_SPEC_DEFAULT` (the module, made on Vulkan, OpenGL and OpenGL ES, and its start-up self-test still decide); `sabotage`: the self-test's own `fx_paste_ps` draw given another FIX, so it must refuse; unset: the build's default (`RD_PASTE_SPEC_DEFAULT` 1: on where the self-test passes; no setting: `rd_paste_spec_ab`; [RENDER_POST.md](RENDER_POST.md#the-glows-paste-by-its-own-entry)) |
| `ICO_RD_GL_LEAN` | `rd_gl_lean.c` | a release candidate's A/B, read in a release candidate's build alone: the lean entries made under Vulkan that OpenGL and OpenGL ES make (all three by default) named instead: `paste` (`fx_paste_ps`), `volumes` (`date_clear_ps` for the shadow volumes), `composites` (`sprite_comp_ps`), `all`, comma-separated; `0`, `off` or `none` none; a word naming no unit the default; each unit's own self-test and switch still decide (`rd_gl_lean`; [RENDER_POST.md](RENDER_PERF_4.md#the-lean-entries-on-opengl-and-opengl-es)) |
| `ICO_RD_REDUCE_HW` | `rd_reduce_hw.c` | 0: the reduction above 1x drawn by `sprite_ps`; 1: by `sprite_reduce_ps` where its gate takes the key and the DrawCB, whatever `RD_REDUCE_HW_DEFAULT` (the module, its start-up self-test and the loss ladder still decide); `sabotage`: the self-test's own draw of the entry given FBA in its first band, so it must refuse; unset: the build's default (`RD_REDUCE_HW_DEFAULT` 1; no setting: `rd_reduce_hw_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-reduction-above-1x-by-its-own-entry)) |
| `ICO_RD_MBLUR_SPEC` | `rd_mblur_spec.c` | 0: the motion blur drawn by `fx_sprite_ps`; 1: by `fx_mblur_ps` where its gate takes the key and the DrawCB, whatever `RD_MBLUR_SPEC_DEFAULT` (the module, its start-up self-test and the loss ladder still decide); `sabotage`: the self-test's own draw of the entry given another FIX, so it must refuse; unset: the build's default (`RD_MBLUR_SPEC_DEFAULT` 1; no setting: `rd_mblur_spec_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-motion-blur-by-its-own-entry)) |
| `ICO_RD_SWAP_LOAD` | `rd_replay.c` | 1: the pass after a staticBlur sprite's swap loads its colour as before; unset: DONT_CARE, the sprite writing every texel (`rd_mblur_spec_ab`'s arm 0) |
| `ICO_RD_SOFT_HW` | `rd_soft_hw.c` | 0: the softening's composite drawn by `sprite_ps`; 1: by `sprite_reduce_ps` where its gate takes the key and the DrawCB, whatever `RD_SOFT_HW_DEFAULT`; `sabotage`: the self-test's twin arm given FBA, so it must refuse; unset: the build's default (`RD_SOFT_HW_DEFAULT` 1; no setting: `rd_soft_hw_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-softenings-composite-by-the-lean-sprite-entry)) |
| `ICO_RD_FLAT_HW` | `rd_flat_hw.c` | 0: an untextured screen draw (the pause menu's dim) drawn by `sprite_ps`; 1: by `sprite_flat_ps` where its gate takes the key and the DrawCB, whatever `RD_FLAT_HW_DEFAULT`; `sabotage`: the self-test's twin arm given FBA, so it must refuse; unset: the build's default (`RD_FLAT_HW_DEFAULT` 1; no setting: `rd_flat_hw_ab`; [RENDER_PERF.md](RENDER_PERF.md#untextured-screen-draws-by-their-own-entry)) |
| `ICO_RD_MASK_SPEC` | `rd_mask_spec.c` | 0: the glow's mask drawn by `fx_frame_ps`; 1: by `fx_mask_ps` where its gate takes the key and the DrawCB, whatever `RD_MASK_SPEC_DEFAULT`; `sabotage`: the self-test's twin arm at another alpha in its first band, so it must refuse; unset: the build's default (`RD_MASK_SPEC_DEFAULT` 1; no setting: `rd_mask_spec_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-glows-mask-by-its-own-entry)) |
| `ICO_RD_A1X_HW` | `rd_a1x_hw.c` | 0: a textured screen draw above 1x (the softening's SCENE into AA0) drawn by `sprite_ps`; 1: by `sprite_a1x_ps` where its gate takes the key and the DrawCB, whatever `RD_A1X_HW_DEFAULT`; `sabotage`: the self-test's twin arm given FBA, so it must refuse; unset: the build's default (`RD_A1X_HW_DEFAULT` 1; no setting: `rd_a1x_hw_ab`; [RENDER_PERF.md](RENDER_PERF.md#screen-draws-above-1x-by-their-own-entry)) |
| `ICO_RD_FX_PLAIN` | `rd_fx_plain.c` | 0: a staticBlur sprite without a blend or a destination read (the glow's WORK2 into WORK0) drawn by `fx_sprite_ps`; 1: by `fx_plain_ps` where its gate takes the key and the DrawCB, whatever `RD_FX_PLAIN_DEFAULT`; `sabotage`: the self-test's twin arm at another RGBAQ, so it must refuse; unset: the build's default (`RD_FX_PLAIN_DEFAULT` 1; no setting: `rd_fx_plain_ab`; [RENDER_PERF.md](RENDER_PERF.md#sprites-without-a-blend-by-their-own-entry)) |
| `ICO_RD_FX_BLEND` | `rd_fx_blend.c` | 0: a staticBlur sprite blended over its destination read from the snapshot (the aura's paste drawn whole, its AURA_WORK into WORK0) drawn by `fx_sprite_ps`; 1: by `fx_blend_ps` where its gate takes the key and the DrawCB, whatever `RD_FX_BLEND_DEFAULT`; `sabotage`: the self-test's twin arm at another RGBAQ, so it must refuse; unset: the build's default (`RD_FX_BLEND_DEFAULT` 1; no setting: `rd_fx_blend_ab`; [RENDER_PERF.md](RENDER_PERF.md#blended-sprites-by-their-own-entry)) |
| `ICO_RD_FX_BOX` | `rd_fx_box.c` | 0: the glow's WORK2 into WORK0 drawn whole by `fx_plain_ps`; 1: its inside (the texels whose 9 x 13 windows lie inside the source) by `fx_box9x13_ps` and the rest by `fx_plain_ps` where its gate takes the DrawCB, whatever `RD_FX_BOX_DEFAULT`; `sabotage`: the self-test's split arm at another RGBAQ in its first band, so it must refuse; unset: the build's default (`RD_FX_BOX_DEFAULT` 1; no setting: `rd_fx_box_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-glows-reduction-at-fixed-taps)) |
| `ICO_RD_FX_STRAIGHT` | `rd_fx_straight.c` | 0: the aura's paste drawn whole and the motion blur drawn whole by their own entries; 1: their inside (the texels covered by the sprite whose GS bilinear taps lie inside the source) by the straight-line entries `fx_straight_aura_ps` and `fx_straight_mblur_ps` and the rest by their own entries where the gate takes the DrawCB, whatever `RD_FX_STRAIGHT_DEFAULT`, behind the self-test; `sabotage`: the self-test's split arm at another RGBAQ in its first band, so both must refuse; unset: the build's default (`RD_FX_STRAIGHT_DEFAULT` 1; no setting: `rd_fx_straight_ab`; [RENDER_PERF_2.md](RENDER_PERF_2.md#straight-line-entries)) |
| `ICO_RD_CRACK_STRAIGHT` | `rd_crack_straight.c` | 0: the crack fill drawn whole by `crack_fill_ps`; 1: its inside (the texels a reach and one from every edge) by the straight-line entries `crack_straight_22_ps` and `crack_straight_32_ps` and the rest by `crack_fill_ps` where the gate takes the fill (its key, a reach of 2 x 2 or 3 x 2, COPY with EARLY, its own column), whatever `RD_CRACK_STRAIGHT_DEFAULT`, behind the self-test; `sabotage`: the self-test's split with KEEP_A the other way inside, so it must refuse; unset: the build's default (`RD_CRACK_STRAIGHT_DEFAULT` 1; no setting: `rd_crack_straight_ab`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-crack-fills-inside)) |
| `ICO_RD_FOG_STRAIGHT` | `rd_fog_straight.c` | 0: the fog drawn by `fog_lut_ps`; 1: by `fog_straight_ps` where the gate takes the draw (its key, Z GEQUAL, a float depth, above 1x, MODULATE with TCC, no PABE, FIX or premultiplied factor, no alpha test), whatever `RD_FOG_STRAIGHT_DEFAULT`, behind the self-test (in `rd_replay_tool` it runs only where this word is set); `sabotage`: the self-test's second replay with FBA the other way, so it must refuse; unset: the build's default (`RD_FOG_STRAIGHT_DEFAULT` 1; no setting: `rd_fog_straight_ab`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-fog-by-one-entry-for-its-one-case)) |
| `ICO_RD_FOG_ZTEST` | `rd_fog_ztest.c` | 0: the fog `fog_straight_ps` draws with SCENE's depth bound tested by its own discard; 1: by the pipeline's depth test GEQUAL at the sprite's depth and `fog_straight_zt_ps` (no discard) where the gate takes the draw (`fog_straight_ps`'s key in the early form: the depth bound read-only, test ALWAYS, no write, no stencil, one sample; Z GEQUAL), whatever `RD_FOG_ZTEST_DEFAULT`, behind the self-test (in `rd_replay_tool` it runs only where this word is set, after `ICO_RD_FOG_EARLY`'s and `ICO_RD_FOG_STRAIGHT`'s); `sabotage`: the self-test's second replay with the test GREATER, so the cell at the fog's Z is not fogged and it must refuse; unset: the build's default, off in every build (`RD_FOG_ZTEST_DEFAULT` 0: a test switch, its self-test not run; `rd_fog_ztest_default`; [RENDER_PERF_4.md](RENDER_PERF_4.md#the-fog-by-the-depth-test)) |
| `ICO_RD_SPRITE_STRAIGHT` | `rd_sprite_straight.c` | 0: the reduction, the shadow levels and composites, the softening's composites, the untextured sprites, the softening in the reduction and the present by their lean entries; 1: each draw whose DrawCB is one of the built cases by that case's straight-line entry (`sprite_straight_*`, `soft_fold_one_ps`, `soft_fold_two_ps`, their fades forms `soft_fold_one_fades_ps` and `soft_fold_two_fades_ps`, `blit_copy_ps`, `blit_copy_tone_ps`), whatever `RD_SPRITE_STRAIGHT_DEFAULT` and `RD_SSTR_FADES_DEFAULT`, behind the self-tests; `sabotage`: each self-test's straight arm with another vertex colour, FIX or source rect in its first band, so it must refuse; unset: the build's default (`RD_SPRITE_STRAIGHT_DEFAULT` 1; the fades forms too, `RD_SSTR_FADES_DEFAULT` 1; no setting: `rd_sprite_straight_ab`; [RENDER_PERF_2.md](RENDER_PERF_2.md#straight-line-entries)) |
| `ICO_RD_REDUCE_FLOAT` | `rd_reduce_float.c` | 0: the reduction's draw at one SCENE texel a pixel by today's entry; 1 or unset: by its float bodies (`reduce_float_tex_ps`, `reduce_float_fades_ps`, the identity by `reduce_float_copy_ps`) behind the start-up self-test, dual-source devices alone; `sabotage`: every taken draw and the self-test's float arm by the copy, so the self-test must refuse and a tinted or stepped picture's bytes must move (`rd_reduce_float_ab`, `rd_reduce_float_ab_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-reductions-texel-function-in-float)) |
| `ICO_RD_SSTR_OWN_RUN` | `rd_sprite_straight.c` | 0: the reduction's sprite, its run flushed by its own command, stays on its lean entry (`sprite_reduce_ps`); 1 or unset: drawn by the straight-line entry of its case through its own run, behind that entry's own conditions; `sabotage`: that draw by `sprite_straight_flat_ps`, so the bytes must differ (`rd_sstr_own_run_ab`, `rd_sstr_own_run_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#straight-line-entries)) |
| `ICO_RD_GLOW_STRAIGHT` | `rd_glow_straight.c` | 0: the glow's paste, its mask and the constant fold drawn whole by `fx_paste_ps`, `fx_mask_ps` and `fx_const_ps`; 1: their inside by the straight-line entries `fx_paste_straight_ps`, `fx_mask_straight_ps` and `fx_const_straight_ps` and the rest by their own entries where the gate takes the DrawCB, whatever `RD_GLOW_STRAIGHT_DEFAULT`, behind the self-test; `sabotage`: the self-test's split arm at another RGBAQ in its first band, so each must refuse; unset: the build's default (`RD_GLOW_STRAIGHT_DEFAULT` 1; no setting: `rd_glow_straight_ab`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-glows-paste-its-mask-and-the-constant-fold)) |
| `ICO_RD_GLOW_CLEANUP_SKIP` | `rd_glow_cleanup.c` | 0: the glow's clean-up (staticBlur.c cleanUpFB, two sprites of SCENE's alpha alone) drawn; 1: left out in a lamps picture where nothing reads SCENE from it to the paste and the paste rewrites SCENE's alpha whole, behind the self-test (SCENE's RGB equal, the alpha equal wherever the paste writes it); `sabotage`: left out in every picture with the glow whatever its plan, and the self-test's second arm without the paste, so the self-test must refuse; unset: on in a release and a release candidate alike (`RD_GLOW_CLEANUP_DEFAULT`); no setting: its start-up self-test (`--game-selftests`); [RENDER_PERF_2.md](RENDER_PERF_2.md#the-glows-clean-up-skipped-in-a-lamps-picture) |
| `ICO_RD_POST_LEAN` | `rd_post_lean.c` | 0: the glow's paste's and the motion blur's insides by their straight-line entries `fx_paste_straight_ps` and `fx_straight_mblur_ps`; 1: by the lean entries `fx_paste_lean_ps` and `fx_mblur_lean_ps` where the gate takes the DrawCB (RGBAQ 128 128 128 128; the paste's FIX 128, FBA off; the motion blur's FIX at most 128), behind the self-test; `sabotage`: the self-test's lean arm with U one source texel on, so each must refuse; unset: on in a release and a release candidate (`RD_POST_LEAN_DEFAULT`; no setting: `rd_post_lean_ab`, `rd_post_lean_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-pastes-and-the-motion-blurs-lean-entries)) |
| `ICO_RD_MBLUR_AXIS` | `rd_mblur_axis.c` | 0: the motion blur's inside by the entry `fx_mblur_axis_ps` stands in for (`fx_mblur_lean_ps` where that is on, else `fx_straight_mblur_ps`); 1: by `fx_mblur_axis_ps`, its sample points from the table the CPU proves (AXIS), where `fx_mblur_lean_ps`'s gate takes the DrawCB and the table of its words is up (from the second picture with them), behind the self-test; `sabotage`: the self-test's table one DISPLAY texel on along x, so it must refuse; unset: on in a release candidate (`RD_MBLUR_AXIS_DEFAULT`; no setting: `rd_mblur_axis_ab`, `rd_mblur_axis_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-motion-blurs-axis-table)) |
| `ICO_RD_AA0_ROWS` | `rd_aa0_rows.c` | 0: the softening's SCENE into AA0 in one pass; 1: in two, the area box's rows into ROWS then AA0's column of them, behind the self-test; `sabotage`: the self-test's rows one sample point off, so it must refuse; `leak`: on, but not held off in the aa0 pairs' and quads' checks after its own, which must then refuse (`rd_aa0_rows_later_checks`); unset: on in a release and a release candidate (`RD_AA0_ROWS_DEFAULT`; no setting: `rd_aa0_rows_ab`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-softenings-decimation-in-two-steps)) |
| `ICO_RD_AURA_ROWS` | `rd_aura_rows.c` | 0: the aura's SCENE into ROWBOX by `fx_aura_rows_ps`; 1: by `fx_aura_rows16_ps` or `fx_aura_rows24_ps` where the gate takes the DrawCB, behind the self-test; `sabotage`: the self-test's fixed arm with U one GS texel on, so it must refuse; unset: on in a release and a release candidate (`RD_AURA_ROWS_DEFAULT`; no setting: `rd_aura_rows_ab`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-auras-rows-at-fixed-taps)) |
| `ICO_RD_AURA_ALPHA` | `rd_aura_alpha.c` | 0: the aura's AURA_WORK into WORK0 above 1x by `fx_frame_ps`; 1: by `fx_aura_alpha_ps` where the gate takes the DrawCB, behind the self-test (in `rd_replay_tool` the self-test runs only where this word is set); `sabotage`: the self-test's fixed arm with U one GS texel on, so it must refuse; unset: on in a release and a release candidate (`RD_AURA_ALPHA_DEFAULT`; no setting: `rd_aura_alpha_ab`, `rd_aura_alpha_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-auras-alpha-into-work0-at-fixed-taps)) |
| `ICO_RD_AURA_LERP` | `rd_aura_lerp.c` | 0: the aura's moved paste (`ICO_RD_AURA_MOVE`) by `fx_frame_ps`; 1: by `fx_aura_lerp_ps` where the gate takes the DrawCB, behind the self-test (run where the move's passed); `sabotage`: the self-test's entry with U one GS texel on, so it must refuse; unset: on in a release and a release candidate (`RD_AURA_LERP_DEFAULT`; no setting: `rd_aura_lerp_ab`, `rd_aura_lerp_sabotage`; [RENDER_PERF.md](RENDER_PERF.md#the-auras-moved-paste-by-its-own-entry)) |
| `ICO_RD_MENU_LEAN` | `rd_menu_lean.c` | 0: the pause menu's textured screen draws by `sprite_ps` and `font_sheet_ps`; 1: each draw whose key and DrawCB the gate takes by its own entry (`menu_tex_ps`, `menu_sheet2_ps` to `menu_sheet4_ps`), whatever `RD_MENU_LEAN_DEFAULT`, behind the self-test; `sabotage`: the self-test's entries with another vertex colour in their first band, so it must refuse; unset: on in a release and a release candidate (`RD_MENU_LEAN_DEFAULT`; no setting: `rd_menu_lean_ab`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-pause-menus-draws-by-their-own-entries)) |
| `ICO_RD_FOG_EARLY` | `rd_fog_early.c` | 0: the fog in its own pass as before; 1: inside SCENE's pass from a copy of the depth taken at an earlier pass's begin (or with the depth bound after its copy), whatever the default, the self-test still deciding (in `rd_replay_tool` it runs only where this word is set); `sabotage`: the self-test takes its copy before its frame's last cells are drawn, so it must refuse; unset: on in a release and a release candidate alike (`RD_FOG_EARLY_DEFAULT`; the device table's `FOG_EARLY`, set by no row, adds nothing) (no setting: `rd_fog_early_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-fog-inside-scenes-pass)) |
| `ICO_RD_FOG_RO` | `rd_fog_ro.c` | 0: the fog's depth from a copy (fog early's held form) or the fog's own pass, as before; 1: the fog reading SCENE's depth in place in SCENE's read-only pass where the device's `depthSampledReadOnly` and fog early allow it, whatever the default, the self-test still deciding; `sabotage`: the self-test's read-only arm reads 0 for the depth, so it must refuse; `wide`: 1 with today's wider tests (every DATE draw a stencil write, the GS's Z write; `rd_fog_ro_narrow_ab`'s arm 0); unset: on behind the self-test where fog early is on (no setting: `rd_fog_ro_ab`; [RENDER_PERF.md](RENDER_PERF_2.md#the-fogs-depth-read-in-place)) |
| `ICO_RD_TURN_ALL` | `rd_turn_all.c` | 0: the turn pass (or the turn fold where it takes the present); 1: the present drawn turned in one pass, the scaled box blit and the overlay too, whatever the default, the self-test still deciding (in `rd_replay_tool` it runs only where this word is set); `sabotage`: the self-test's sprites turned the wrong way, so it must refuse; unset: the device table's `TURN_ALL` (no row sets it), else the build's default, on in a release and a release candidate alike (no setting: `rd_turn_all_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-present-drawn-turned-in-one-pass)) |
| `ICO_RD_AURA_MOVE` | `rd_aura_move.c` | 0: the aura with its break as before; 1: its small passes at the shadow break and its paste inside SCENE's open pass by the As blend where the pass cannot read its own colour, whatever the default, the self-test passed first; `sabotage`: the self-test's paste without the factor output, which it must refuse (`rd_aura_move_ab`, `rd_aura_move_sabotage`) |
| `ICO_RD_AA0_QUADS` | `rd_aa0_quads.c` | 0: the softening's SCENE into AA0 without bilinear quads (by pairs and loads), whatever the default; 1: the box's whole-weight 2 x 2 blocks by one bilinear tap each in `sprite_a1x_ps`, the self-test passed first; `sabotage`: the self-test's on arm given another SCENE colour on one stripe, so it must refuse (`rd_aa0_quads_ab`, `rd_aa0_quads_sabotage`; [RENDER_PERF.md](RENDER_PERF_2.md#the-softenings-decimation-by-bilinear-quads)) |
| `ICO_RD_AA0_FIXED` | `rd_aa0_fixed.c` | 0: the softening's SCENE into AA0 without the fixed-taps entries, whatever the default; 1: by the entry of the draw's steps where there is one (240 x 206, 239 x 180, 380 x 161), the self-test passed first; `sabotage`: the self-test draws each case through another case's entry, so it must refuse (`rd_aa0_fixed_ab`, `rd_aa0_fixed_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-softenings-decimation-at-fixed-taps)) |
| `ICO_RD_A1X_FORM` | `rd_a1x_form.c` | 0: the softening's SCENE into AA0 by `sprite_a1x_ps`'s arms, whatever the default; 1: by the loads or the pairs entry, the self-test passed first; `sabotage`: the self-test draws the loads entry's arm at the next step down, so it must refuse (`rd_a1x_form_ab`, `rd_a1x_form_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#one-entry-a-form)) |
| `ICO_RD_ZFIRST` | `rd_zfirst.c` | 0: an alpha-test split as its two passes, whatever the default; 1: the splits without blending drawn by depth first (the passing pixels' depth, every pixel's colour at the depth test without the discard, then the failing pixels), the self-test passed first (in `rd_replay_tool` it runs only where this word is set); `sabotage`: the form without its failing pass, so the self-test must refuse; unset: tested at start-up in a release candidate (`ICO_RC_TOOLS`) for the rc bench's row, off in play (`rd_zfirst_ab`, `rd_zfirst_sabotage`; [RENDER_PERF.md](RENDER_PERF_2.md#the-alpha-test-split-by-depth-first)) |
| `ICO_RD_VU_LEAN` | `rd_vu_lean.c` | 0: list 0's no-planes passes by `vu_np_ps`, whatever the default; 1: by the lean entries without the self-test (`rd_replay_tool` runs none), their pipelines made at the next replay's start; `held`: the build's default, held until the start-up self-test passes (the tool runs it under `--game-selftests`); `sabotage`: held, and the CPU's rule lets DECAL through, so the self-test must refuse; `leak`: the mutant, held but its entries taken during the other start-up checks, which `rd_vu_lean_order` must catch; unset: on behind the self-test (`rd_vu_lean_ab`, `rd_vu_lean_selftest`, `rd_vu_lean_sabotage`, `rd_vu_lean_order`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-scenes-own-fragments-by-lean-entries)) |
| `ICO_RD_VU_PM` | `rd_vu_pm.c` | 0: the additive and subtractive VU passes by `vu_np_ps` and `vu_ps`; 1: by the premultiplied lean entries (`vu_np_pm*_ps`, `vu_pm*_lod_*_ps`) without the self-test (`rd_replay_tool` runs none), their pipelines made at the next replay's start; `held`: held until the start-up self-test passes (the tool runs it under `--game-selftests`); `sabotage`: held, and the CPU's rule lets DECAL through, so the self-test must refuse; unset: on in a release and a release candidate behind the self-test (`RD_VU_PM_DEFAULT`) (no setting: `rd_vu_pm_ab`, `rd_vu_pm_selftest`, `rd_vu_pm_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-premultiplied-vu-draws-by-lean-entries)) |
| `ICO_RD_VU_EARLY` | `rd_vu_early.c` | 0: the premultiplied and lean passes with a discard by their entries (the depth test after the pixel); 1: by their early twins (`vu_early_*_ps`) where the pass writes no depth and no stencil, without the self-test (`rd_replay_tool` runs none), their pipelines made at the next replay's start; `held`: held until the start-up self-test passes (the tool runs it under `--game-selftests`, after the premultiplied entries' own); `sabotage`: held, and the CPU's rule does not look at the Z write, so the self-test must refuse; unset: on in every build behind the self-test (`RD_VU_EARLY_DEFAULT`; no setting: `rd_release_on_default`, `rd_vu_early_ab`, `rd_vu_early_selftest`, `rd_vu_early_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-premultiplied-passes-depth-test-before-their-pixels)) |
| `ICO_RD_ZC_FAST` | `rd_zc_fast.c` | 0: the zero cut's sprite test by the reference (`rd_zc_sprite_cut`) at every sprite; `sabotage`: the footprint tables made with every footprint's maxima halved, so the A/B must see a difference; unset or 1: the tables (exact, no setting: `rd_zc_fast_ab`, `rd_zc_fast`; [RENDER_PERF_3.md](RENDER_PERF_3.md#the-zero-cuts-sprite-test-from-a-footprint-table)) |
| `ICO_RD_ZERO_CUT` | `rd_zero_cut.c` | 0: lists 4-6's additive and subtractive VU commands drawn whole; 1: their zero work left out where SCENE's alpha is written again before any read (FIX 0 meshes, particle sprites that add nothing, the rest of a particle command in runs under its live boxes' scissors), without the self-test (`rd_replay_tool` runs none); 0 and 1 also end its timing in play (`rd_zc_judge.h`); `held`: held until the start-up self-test passes (the tool runs it under `--game-selftests`); `sabotage`: held, and every live box twelve GS pixels smaller, so the self-test must refuse; unset: on behind the self-test (`RD_ZERO_CUT_DEFAULT`) (no setting: `rd_zero_cut_ab`, `rd_zero_cut_selftest`, `rd_zero_cut_sabotage`; [RENDER_PERF_2.md](RENDER_PERF_2.md#lists-4-6s-zero-work-not-drawn)) |
| `ICO_RD_TRY_ROW` | `rd_try_rows.c` | the index of one of the rc bench's experiment rows (`rd_try_rows.h` RD_TR_*: 0 the aura's work buffer at the game's size, 1 list 11's fade folded into the reduction, 2 and 3 the scene at 0.85 and 0.75 of its size, 4 the glow's WORK2 at the game's size, 5 and 6 the fog at half and quarter size, `rd_try_fog_half.c`: these two draw from the replay before's fog words, so use `--repeat 2`) in force for a whole replay, for `rd_replay_tool`'s picture A/B; unset, no row (play never has one) |
| `ICO_RD_PP_ROW` | `rd_vu_pp_rows.c` | one of the rc bench's VU pre-pass rows held for the run, read at the first replay after the start-up self-tests: `off` (every VU draw evaluates its corners in its own vertex shader), `on`, `twice` (the record's two passes drawn once more), `compute` (the record by compute dispatches where the vertex shaders store it), `stores` (the reverse), `skin` (the VU skin check held off, the skinned commands to the native draw); one line says whether it could run; unset: none; no setting ([RENDER_PERF_3.md](RENDER_PERF_4.md#the-vu-pre-passs-passes)) |
| `ICO_RD_PP_KEYS` | `rd_vu_pp_rows.c` | a file path: each replay's recorded VU pre-pass entries appended, one line an entry (`replay R entry I key K vertices V`: the content key over its program, constants, frame, source and vertices), for `docs/port/evidence/perf/pp_keys.py`; unset: nothing written; no setting ([RENDER_PERF_3.md](RENDER_PERF_4.md#the-vu-pre-passs-passes)) |
| `ICO_RD_FOLD_DEAD` | `rd_fold_dead.c` | 0: list 11's last sprites drawn whole where the fades fold is refused; 1 (the default): the dead ones (a lerp of factor 0, or under a later factor 0x80, whose alpha a later sprite of the run writes again) left out; `sabotage`: every factor-0 sprite of the run left out, which the unit test must catch |
| `ICO_RD_REDUCE_WINDOW` | `rd_reduce_window.c` | 0: the reduction drawn into DISPLAY and the present reading DISPLAY, as before; 1 (the default): where only the present reads DISPLAY, the reduction drawn straight into the window's image in the present's pass (`reduce_window_ps`), DISPLAY drawn from SCENE only for its other readers; `sabotage`: the map moved one SCENE texel right, so the picture must differ (`rd_reduce_window`, `rd_reduce_window_sabotage`, `rd_reduce_window_ab`; [RENDER_PERF_4.md](RENDER_PERF_4.md#the-reduction-into-the-window)) |
| `ICO_RD_TWIN_FAKE_UNMADE` | `rd_pipeline.c` | the twins' queue held "not made yet" for a start-up check: a gathering replay does not name a lean or premultiplied entry's key (the phone's check frames, whose own pipelines are not made while they gather), and `once`: the check's first waited make makes nothing, the next ones do (the check must wait and pass); `1`: none ever makes anything (the check must say "held (self-test not run: pipelines not made", never failed); unset: off (no setting: `rd_vu_pm_unmade`, `rd_vu_pm_nevermade`, `rd_vu_lean_unmade`, `rd_vu_lean_nevermade`; [RENDER_PERF_2.md](RENDER_PERF_2.md#a-checks-pipelines-made-before-it-draws)) |
| `ICO_RD_VU_LEAN_NODUAL` | `rd_vu_lean.c` | 1: the lean entries' self-test also draws its frame under the two-pass blend on a device with dual-source blending (a release candidate's arm outside one), so the bench's rows without dual-source blending may draw the twenty two-pass entries (`rd_nodual_bench_ab_*`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-scenes-own-fragments-by-lean-entries)) |
| `ICO_RD_VU_LEAN_TWOWAY` | `rd_vu_lean.c` | 1: the two-way line outside a release candidate: before the native draw's own start-up check, that check drawn twice without its verdict, without and with the lean entries' modules made (`rd_vu_lean_order`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-scenes-own-fragments-by-lean-entries)) |
| `ICO_RD_CHECKS_WATCH` | `rd_start_checks.c` | 1: the start-up checks' turn rule watched in any build (a unit's module, pipeline or draw outside its turn counted and said); 0: not watched, whatever the build (a release candidate's and a debug build watch it); unset: the build's way (`rd_start_checks`, `rd_start_checks_order`; [RENDER_PERF_2.md](RENDER_PERF_2.md#the-start-up-checks-order)) |
| `ICO_RD_ABOVE1X_WAIT` | `rd_start_checks.c` | 0: at 1x too, the pipelines and start-up checks of the units that draw only above it are made and run at the start, as is so where one of their own words is set; unset: they wait for the first picture above 1x (`rd_above1x_wait`) |
| `ICO_RD_FOLD_IDLE` | `rd_fades_fold.c` | 0: the fades fold's steps that change no texel run in the reduction all the same; unset: left out (`rd_fades_fold_idle_ab`, `rd_fades_fold_thin_ab`) |
| `ICO_RD_CHECKS_ONLY` | `rd_start_checks.c` | the table's check names split by commas (e.g. `lamps,reduce above 1x`): a check run from the table that it does not name is skipped, its unit left undecided (off), and `rd: start-up check "<name>" skipped (ICO_RD_CHECKS_ONLY)` said on stderr; a nested check needs its outer one named too (the lamps' checks run inside `lamps`). The fixture A/B tests of one unit set it in both runs so that neither pays every other unit's start-up checks (on lavapipe about 25 s of a 30 s replay of a phone frame); both runs then draw with the other units off, so the pair still differs by the unit alone. Unset or empty: every check runs |
| `ICO_RD_MBLUR_DIRECT`, `ICO_RD_MBLUR_TWO`, `ICO_RD_MBLUR_ONE` | `rd_mblur_forms.c` | each 0 or 1: the motion blur's direct taps, its two hardware taps, its one hardware tap off or on in `fx_mblur_forms_ps` (each behind its start-up self-test; the two and the one ride on the direct taps), whatever the defaults (`RD_MBLUR_DIRECT_DEFAULT` 1, the two taps a release candidate's, the one tap off); `sabotage`: that form's self-test draw given another RGBAQ in its first band, so it must refuse (`rd_mblur_forms_ab`, `rd_mblur_forms_sabotage`; [RENDER_PERF.md](RENDER_PERF_2.md#the-motion-blurs-forms)) |
| `ICO_RD_MBLUR_GATHER` | `rd_mblur_gather.c` | 0 or 1: the motion blur's DISPLAY by three gathers in its own entry `fx_mblur_gather_ps` off or on (behind its start-up self-test), whatever the default (a release candidate's on); `sabotage`: its self-test's gathers draw given another RGBAQ in its first band, so it must refuse (`rd_mblur_gather_ab`, `rd_mblur_gather_sabotage`; [RENDER_PERF.md](RENDER_PERF_2.md#the-motion-blurs-three-gathers)) |
| `ICO_RD_AA0_PAIRS` | `rd_aa0_pairs.c` | 0: the softening's SCENE into AA0 with every tap of the area box loaded, whatever the default; 1: the box's whole-weight neighbours on x fetched by one bilinear tap each, the self-test passed first (`rd_aa0_pairs_ab`); unset: the device table's `AA0_PAIRS` (no row sets it), else the build's default, on in a release and a release candidate alike, held until its self-test passes |
| `ICO_RD_MBLUR_PASS` | `rd_mblur_pass.c` | 0: the motion blur by its swap as before; 1: inside SCENE's open pass by the constant-factor blend where the pass cannot read its own colour, whatever the default, the self-test still deciding (its shown-picture case refuses it, so 1 draws nothing; in `rd_replay_tool` it runs only where this word is set); `bench`: drawn as the rc bench's priced row draws it, behind the self-test's SCENE case alone; `sabotage`: the self-test's Cs not premultiplied, so it must refuse; unset: the device table's `MBLUR_PASS` (no row sets it), else off (a release candidate runs the self-test for the bench's priced row; no setting: `rd_mblur_pass_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-motion-blur-inside-scenes-pass)) |
| `ICO_RD_MBLUR_LOCAL` | `rd_mblur_local.c` | 0: the motion blur on the local read by `fx_local_ps` as before; 1: by its own entry `fx_local_mblur_ps` where the device has the local read, whatever the default, the self-test still deciding (in `rd_replay_tool` it runs only where this word is set); `sabotage`: the self-test's draw through the entry given another FIX, so it must refuse; unset: the device table's `MBLUR_LOCAL` (the row `mali` sets it), else on in a release candidate (`ICO_RC_TOOLS`), else off (no setting: `rd_mblur_local_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-motion-blur-by-its-own-entry-on-the-local-read)) |
| `ICO_RD_SOFT_FOLD` | `rd_soft_fold.c` | 0: the softening's composites drawn in their own pass on SCENE; 1: applied in the reduction by `soft_fold_ps` where its plan takes the frame, whatever `RD_SOFT_FOLD_DEFAULT` (the module, its start-up check and the loss ladder still decide); `sabotage`: the start-up check's fold arm draws the second composite at a FIX 16 higher, so the gate must refuse; unset: the build's default (`RD_SOFT_FOLD_DEFAULT` 1, in a release and a release candidate alike; no setting: `rd_soft_fold_ab`; [RENDER_POST.md](RENDER_PERF.md#the-softening-in-the-reduction)) |
| `ICO_RD_CRACK_GATHER` | `rd_crack_fill.c` | 1 or unset: the crack fill's early test by two gathers where its start-up self-test passed (a reach of at most 2); 0: by its loads (`RD_CRACK_GATHER_DEFAULT` 1; no setting: `rd_crack_work_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-crack-fills-early-test-by-gathers)) |
| `ICO_RD_REDUCE_SPEC` | `rd_reduce_spec.c` | 0: the reduction at scale 1 drawn by `fx_sprite_ps`; 1: by `fx_reduce_ps` where its gate takes the DrawCB, whatever `RD_REDUCE_SPEC_DEFAULT` (the module, Vulkan alone, its start-up self-test and the loss ladder still decide); `sabotage`: the self-test's own `fx_reduce_ps` draw given another tint, so it must refuse; `rowsabotage`: the same where DISPLAY has full rows alone (`rd_display_checks_rows`); unset: the build's default (`RD_REDUCE_SPEC_DEFAULT` 1: on where the self-test passes; no setting: `rd_reduce_spec_ab`; [RENDER_POST.md](RENDER_PERF.md#the-reduction-by-its-own-entry)) |
| `ICO_RD_CONST_BEFORE` | `rd_const_read.c` | `sabotage`: the clear skip's lazy clear pended at a target's first touch is noted for the constant read as of that touch instead of the action before, so a sprite reading the target right after a partial draw into it takes the clear's colour (the fault the clear due's self-test caught); tests only (`rd_pass_cut_const_sabotage`, which must see `rd_pass_cut` 2d fail) |
| `ICO_RD_CONST_SPEC` | `rd_const_spec.c` | 0: the constant fold's alpha alone drawn by `fx_sprite_ps`; 1: by `fx_const_ps` where its gate takes the DrawCB, whatever `RD_CONST_SPEC_DEFAULT` (the module, its start-up self-test and the loss ladder still decide); `sabotage`: the self-test's own `fx_const_ps` draw given another alpha in its first band, so it must refuse; unset: the build's default (`RD_CONST_SPEC_DEFAULT` 1: on where the self-test passes; no setting: `rd_const_spec_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-constant-fold-by-its-own-entry)) |
| `ICO_RD_FOG_TILER` | `rd_fog_path.c` | 0: a tile-based GPU without the local read tries the fog's depth copy first, as before; unset or 1: the depth read in place first (the default; the fog's self-test still takes the first path that passes; a start after a lost one keeps the copy first; no setting: `rd_fog_one_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-fog-in-one-pass)) |
| `ICO_RD_FOG_FILL` | `rd_fog_one.c` | 0: the crack fill keeps its own pass after lists 4-6; 1: drawn first in the fog's own pass with `fog_crack_ps` after it wherever the fog reads SCENE's depth in place or through its copy (the modules, its start-up self-test and the loss ladder still decide: its case with a draw after the fog refuses it on every device, so 1 draws nothing; `rd_replay_tool` runs the self-test where it is set); `bench`: drawn as the rc bench's priced row draws it, behind the self-test's case without a draw after the fog alone; `sabotage`: the self-test's fog leaves the crack's shift out, so it must refuse; unset: the build's default, off in every build (a release candidate still runs the self-test for the bench's row; no setting: `rd_fog_one_ab`, `rd_fog_one_sabotage`; [RENDER_PERF.md](RENDER_PERF.md#the-fog-in-one-pass)) |
| `ICO_RD_ALPHA_DROP` | `rd_alpha_drop.c` | 0: every shadow composite's alpha pass drawn; 1: not drawn where the proof holds, whatever `RD_ALPHA_DROP_DEFAULT`; `sabotage`: not drawn where the proof refused it (a target must differ); unset: the build's default (`RD_ALPHA_DROP_DEFAULT` 1; no setting: `rd_alpha_drop_ab`; [RENDER_PERF.md](RENDER_PERF.md#the-composites-alpha-passes-not-drawn)) |
| `ICO_RD_BENCH_HIST` | `rd_bench_run.c` | 0: the bench's picture check leaves its history out (the targets the frame reads before it writes them are not written back before each compared replay), the mutant of `rd_bench_hist_ab`; unset: written back ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate)) |
| `ICO_RD_BENCH_NODUAL_ONLY` | `rd_nodual_bench.c` | 1: the rc bench's candidates (`rd_replay_tool --bench K --bench-candidates DIR`) are the baseline and the rows without dual-source blending alone (`rd_nodual_bench_ab_local`, `rd_nodual_bench_ab_plain`: lavapipe has the feature, so the rows draw the two-pass blend on it and their draws and passes are held to `ICO_VK_FAKE_NO_DUAL=1`'s; [RENDER_PERF.md](RENDER_PERF_2.md#the-scene-without-dual-source-blending-on-the-bench)); unset: every candidate; no config key |
| `ICO_RD_BENCH_PAIRED` | `rd_bench_run.c` | N (1 to 3): `rd_replay_tool --bench K` times on the window's paired schedule, N alternations a row of a baseline half and the row's (ABBA), each half 1 replay passed over and K timed ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-paired-schedule)); unset: the rounds' schedule; no config key |
| `ICO_RD_BENCH_CAL` | `rd_gpuclock.c` | `1`: rd_replay_tool's bench draws the calibration pass at every replay's walk end (off there by default, so the host's lavapipe runs keep their length); `0`: off in the window's bench too, where it is on by default ([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-calibration-pass)); no config key |
| `ICO_UI_FPS_OUTLINE` | `port/ui/ui_fps_text.c` | a release candidate's build alone: 1 the Frame rate counter in the menus' lettering with its dark outline, 0 the plain font's white letters, whatever `UI_FPS_OUTLINE_DEFAULT` (`ui_fps.h`, the outlined form), for a play-through on the phone in either form (the bench's rows "the frame rate counter drawn ..." price both, [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md)); read once, logged once; unset: the build's default; no config key |
| `ICO_RD_BENCH_ROWS` | `rd_bench_run.c` | ROWS as the remote's `bench-run ROWS` takes it (families or parts of row names, [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#rows-chosen-by-the-host)): the tool's bench runs the baseline and those rows alone; a malformed one ends the bench with its reason; unset: every row; no config key |
| `ICO_RD_VOLUME_FS` | `rd_volume_fs.c` | 0: the shadow volumes drawn by `sprite_ps`; 1: by `date_clear_ps` (no colour output, no discard) whatever `RD_VOLUME_FS_DEFAULT` (Vulkan, OpenGL and OpenGL ES unless a release candidate's `ICO_RD_GL_LEAN` leaves the unit out, single-sampled passes and its start-up self-test still decide); `sabotage`: the self-test's own `date_clear_ps` replays draw each increment as a decrement, so it must refuse; set to any value, `rd_replay_tool` runs the self-test after `rd_init` (unset it does not, and the volumes keep `sprite_ps` there; the game always runs it). No setting: `rd_volume_fs_ab`, `rd_volume_fs_sabotage`, `rd_volume_fs_gles` |
| `ICO_RD_VOLUME_BOUNDS` | `rd_volume_bounds.c` | 0: the shadow volumes drawn whole; 1: their closed groups under the depth bounds test whatever `RD_VOLUME_BOUNDS_DEFAULT` (Vulkan with `depthBounds`, the gates and its start-up self-test still decide); `sabotage`: the self-test's bounded replay cuts each group's upper bound to its least depth, so it must refuse (no setting; `rd_volume_bounds_selftest`, `rd_volume_bounds_sabotage`; [RENDER_POST.md](RENDER_PERF_2.md#the-shadow-volumes-depth-bounds)) |
| `ICO_RD_VOLUME_BOUNDS_FAKE` | `rd_volume_bounds.c` | 1: the volumes' plan, order and draws taken with no range set on a device without `depthBounds` (lavapipe), so the self-test checks the glue; its sabotage leaves the bounded groups' decrements out (`rd_volume_bounds_fake_selftest`, `rd_volume_bounds_fake_sabotage`) |
| `ICO_RD_VOLUME_PAIRS` | `rd_volume_pairs.c` | 0: the shadow volumes' shared side quads drawn; 1: the exact pairs left out whatever `RD_VOLUME_PAIRS_DEFAULT` (the gates and its start-up self-test still decide); `all`: every shared pair left out, the earlier form, not exact (held by the self-test's bound; the A/Bs' and the bench's form); `sabotage`: the self-test leaves out only the increment of each exact pair, so it must refuse (no setting; `rd_volume_pairs_selftest`, `rd_volume_pairs_sabotage`; [RENDER_PERF_4.md](RENDER_PERF_4.md#the-shared-side-quads-made-exact)) |
| `ICO_RD_COMP_SPEC` | `rd_comp_spec.c` | 0: the shadow composites and levels drawn by `sprite_ps`; 1: by `sprite_comp_ps` where the gate takes the key and the DrawCB, whatever `RD_COMP_SPEC_DEFAULT`, and without dual-source blending by `sprite_comp_ps_nodual` on any class, whatever its device-table row (the module, Vulkan, OpenGL and OpenGL ES unless a release candidate's `ICO_RD_GL_LEAN` leaves the unit out, no exact blend, single-sampled passes and the start-up self-test still decide); `sabotage`: the same, and the self-test's second arm draws one band with its vertex alpha one lower, so it must refuse; `sabotage-date`: the same, and the second arm draws the DATE band with DATM 1, so it must refuse; set to any value, `rd_replay_tool` runs the self-test after `rd_init` (unset it does not, and the composites keep `sprite_ps` there; the game always runs it); unset: the build's default (`RD_COMP_SPEC_DEFAULT` 1; no setting: `rd_comp_spec_ab`, `rd_comp_spec_gles`; [RENDER_POST.md](RENDER_POST.md#the-shadow-composites-by-their-own-entry)) |
| `ICO_RD_VU_COMPUTE_CLASS` | `rd_vu_class.c` | 1: the VU record by compute dispatches in place of the vertex stores on any device that offers both (the PowerVR class's rule; a `[dev] vu_record` asked for by name wins), 0: off; unset: `RD_VU_COMPUTE_CLASS_DEFAULT` (1: on the PowerVR D-Series DXT-48-1536 alone, the rest of the PowerVR class under Vulkan off by default) (no setting: `rd_vurecord_ab_compute_class`; [RENDER_POST.md](RENDER_POST.md#the-vu-record-by-compute-on-the-powervr-d-series-dxt)) |
| `ICO_RD_NO_VOLUME_POISON` | `rd_no_volume.c` | 1: the zero clears a window with no volume owes are written magenta and none is left out for a target that holds zero, so any reader of the count or a level the walk does not draw shows in the picture (`rd_no_volume_break_ab`'s phonepoison row: every PNG but SHADOW0-2 the same bytes) |
| `ICO_RD_EMPTY_SKIP` | `rd_shadow_box.c` | 0: a shadow composite whose level's box is empty drawn as before (its DATE snapshot or stencil set-up taken, nothing drawn), 1 or unset: skipped with its set-up on every device (no setting: `rd_empty_skip_ab`, `rd_date_one`; `rd_shadow_box_ab` pins 0; [RENDER_POST.md](RENDER_POST.md#one-date-set-up-for-the-shadow-composites)) |
| `ICO_RD_DATE_ONE` | `rd_date_one.c` | 0: every shadow composite takes its own DATE snapshot or stencil set-up, 1 or unset: a composite after one that cannot set the alpha's top bit (the bound checked a picture) uses that one's, on every device, `force`: the same ignoring the bound (the sabotage test: the pictures may differ; `rd_date_one`) (no setting: `rd_date_one_ab`, `rd_date_one`; `rd_date_cut_ab` pins 0; [RENDER_POST.md](RENDER_POST.md#one-date-set-up-for-the-shadow-composites)) |
| `ICO_RD_STENCIL_PACKED` | `rd_stencil_selftest.c` | 1: every pass on a depth loads and stores its stencil with the depth, 0: inside the shadow window only whatever the class and the fog's path (the self-test still runs where the renderer runs its self-tests), unset: the decision (the window only on the in-place path, and on the local read on the PowerVR class or on OpenGL ES after its self-test; no setting; 1 is a release candidate's A/B on OpenGL ES: `rd_stencil_ab`, `rd_stencil_selftest`, `rd_gles_stencil_cut_ab`) |
| `ICO_RD_AURA_PASTE` | `rd_aura_paste.c` | 0: the aura's paste drawn whole; unset or 1: as the alpha alone over the SCENE rows that read only FEED128 rows proven alpha 0, the paste over the band, on every device with the local read, and without it through a copy of the band's rows; `band`: as 1, whatever the start-up check said; `sabotage`: the check's band drawn as the alpha alone, which it refuses (no config key: `rd_aura_paste_ab`; [RENDER_POST.md](RENDER_POST.md#the-auras-paste-as-its-constant-part)) |
| `ICO_RD_AURA_LOCAL` | `rd_aura_local.c` | 0: the aura's paste on the local read by `fx_local_ps`; `sabotage`: its check refuses (no config key: `rd_aura_local`) |
| `ICO_RD_CRACK_SWAP` | `rd_crack_fill.c` | 0: the crack fill's snapshot copied; unset or 1: SCENE's colour swapped with its snapshot texture where the fill takes it (no copy, the fill's pass not loaded, every texel drawn), where the start-up self-test passed and the draw is not held (no config key: `rd_crack_work_ab`, `rd_crack_test`; [RENDER_POST.md](RENDER_POST.md#the-crack-fills-snapshot-by-the-swap)) |
| `ICO_RD_CRACK_TAP2` | `rd_crack_fill.c` | 0: the general crack shader reads every tap; unset or 1: at a reach of at most 2 it leaves a texel with neither immediate neighbour in front on an axis at once (the same verdicts; no config key: `rd_crack_work_ab`, `rd_crack_test`) |
| `ICO_RD_FILL11` | `rd_fill11.c` | 0: the crack fill keeps its own pass where it is due (its depth twins' self-test still runs and is logged); 1: its draw held to list 11's first screen draw on SCENE and drawn as that pass's first draw over a scratch depth where nothing between touches SCENE, on any device class where the self-test passes; unset: off (the default in this release, `RD_FILL11_DEFAULT`; with it on, the class's: the PowerVR phone and the desktop classes where the self-test passes, not the Arm, Qualcomm and Apple classes; the same bytes; no config key: `rd_fill11_ab`, `rd_fill11_gl`, `rd_crack_test` forces it; [RENDER_POST.md](RENDER_POST.md#the-crack-fill-in-list-11s-pass)) |
| `ICO_RD_FILL11_POISON` | `rd_fill11.c`, `rd_crack_fill.c` | 1: what the crack fill in list 11's pass leaves undefined is made garbage, as a tile-based GPU leaves it and lavapipe does not: its passes' colour loaded DONT_CARE cleared to magenta (every texel must be written), the scratch depth and stencil cleared to 0.5 and 0x5A (no draw may depend on them); unset: as the device does (no config key: `rd_crack_fill11*`, `rd_fill11_ab`; [RENDER_POST.md](RENDER_POST.md#the-crack-fill-in-list-11s-pass)) |
| `ICO_RD_LATE_PASS` | `rd_late_pass.c` | 0: the late passes on SCENE off (the crack fill drawn where `rd__crack_fill_place` puts it, in its own pass after the glow's alpha; list 11's draws with SCENE's depth); 1 or `all`: every part on, `fill`: the crack fill's draw held to the aura's paste pass under the glow's DARK plan, `defer`: the glow's paste under LAMPS and WHOLE drawn in the aura's paste pass, `join`: list 11's draws that use no depth in the open pass without it, each on any device and backend; unset: the profile's (every part on a tile-based GPU under Vulkan, the join alone elsewhere, where the fx plan reads by the local read; the join an accepted divergence, DIVERGENCES.md VD-31; no config key: `rd_late_pass_ab`, `rd_late_pass_gl`; [RENDER_POST.md](RENDER_POST.md#the-late-passes-on-scene)) |
| `ICO_RD_SCENE_HOLD` | `rd_hold.c` | 0: the paused scene's hold off (every paused picture drawn in full); `paused`: `rd_replay_tool` marks its frame paused (the `--repeat` ticks of one fixture; the start-up self-tests' own frames are not), its replays that present nothing (`--pass-dump`) taken as pictures, the hold's own rules and device checks still in force; unset: on where they hold, frames paused by the game's own pause (no config key: `rd_hold_ab`; [RENDER.md](RENDER.md#the-paused-scenes-hold)) |
| `ICO_RD_HOLD_MOVING` | `rd_hold.c` | 0: every take of the paused scene's hold copies SCENE at list 11, as before; 1 or unset: a take leaves the copy out while the scene moves under the menu (its lists key differs from the picture before's, which differed from the one before it), the picture the same (`rd_hold`; [RENDER.md](RENDER.md#the-paused-scenes-hold)) |
| `ICO_RD_LAMPS` | `rd_lamps.c` | 0: every part off (under the glow's lamps plan the lamps' pass on WORK2 drawn whole and WORK2_PAD's band drawn as recorded; under the dark plan WORK0's alpha sprite a clear at the chain's place; under the whole plan the band drawn); 1 or `all`: every part, or words joined by `,` or `+`: `area` the lamps' pass over the lamps' tiles and the region the last lamps frame lit, `pad` the band a lazy clear, `owed` the dark plan's WORK0 alpha sprite a lazy clear where nothing later touches WORK0, `wholepad` the band a lazy clear under the whole plan, `fold4` two staticBlur pairs a pass, `lowres` WORK2 at the GS frame's size above 1x with its own depth and the GS bilinear's reduction (not byte-identical, DIVERGENCES.md VD-32; read once a run, never in `1` or `all`), `lowresbox` the same with the above-1x box's reduction, `lowresbias` with the slope bias at a fractional sample point, `lowreshy` with bilinear on a plane and the nearest texel off it, `lowres4` with the farthest of four texels for its depth, `lowresp` with the nearest texel's alone, `lowres2x` WORK2 at twice the GS size with the box (four samples a GS pixel), `lowresms` WORK2 at the GS size resolved in the pass from 4 samples (where the device and its self-test allow, else lowres off), `lowresms8` the same with 8, `fillpaste` the crack fill's snapshot taken where it lands in the paste's pass (exact; the tile class under Vulkan with lowres; `rd_lamps_fillpaste_ab`), `fillhold` the crack fill's hold past the lamps under `lowres`, `glowblur` the glow's ten blur pairs as two passes of float filtering in lamps and whole frames at every scale, Original 1x included (not byte-identical, DIVERGENCES.md VD-33; never in `1` or `all`; the value `noglowblur` alone: the class's default with the glow blur pinned off whatever `RD_GLOW_BLUR_DEFAULT`, for the tests that compare with the game's exact chain: `rd_glow_light_ab`, `tools/native_frame_check.py`; `rd_glow_blur_ab`, [RENDER_POST.md](RENDER_POST.md#the-glows-blur-in-two-passes)), each on any class and backend (the area and the fold only where their start-up self-tests passed, under Vulkan); unset: the profile's (the band, owed and wholepad everywhere, fillhold nowhere, the area on the PowerVR and desktop classes under Vulkan where the pass area is on, the fold nowhere, lowresms on the PowerVR class under Vulkan where its checks and self-test pass (`RD_LAMPS_MS_DEFAULT` 1), the plain lowres where the build's `RD_LAMPS_LOWRES_DEFAULT` is 1, glowblur where the build's `RD_GLOW_BLUR_DEFAULT` is 1 (0 in v0.11.5); no config key: `rd_lamps_ab`, `rd_lamps_gl`, `rd_lamps_lowres_ab`; [RENDER_POST.md](RENDER_POST.md#the-lamps-glow-for-less)) |
| `ICO_RD_LAMPS_POISON` | `rd_lamps.c`, `rd_replay_tiler.c` | 1: WORK2 cleared to magenta before every lamps pass drawn whole, so a pass that relied on WORK2's earlier contents where it should not shows it on lavapipe, and WORK0's swapped-in colour cleared to magenta before every pass of two blur pairs, so a texel that pass does not write shows (`rd_lamps_ab`'s phonep runs); under `lowres` WORK2's own depth cleared to 0.375 before `depth_down_ps` writes it (`rd_lamps_lowres_ab`'s poison row); under `glowblur` WORK0 cleared to magenta between the two passes, so a texel the down pass does not write shows (`rd_glow_blur_ab`'s poison row) |
| `ICO_RD_DATE_CUT` | `rd_date_cut.c` | 0: every DATE snapshot's pass begun with its target's depth, 1 or unset: a pass whose draws neither test nor write the depth begun without it (the DATE snapshot path only; no setting: `rd_date_cut_ab`, `rd_date_cut`) |
| `ICO_RD_AURA_BOX` | `rd_aura_box.c` | 1: the aura's read of SCENE into FEED128 above 1x in two passes (ROWBOX, then FEED128's sum), 0: in one, `auto` or unset: the profile's (on on a tile-based GPU; `[dev] aura_box`; `rd_aura_box_ab`, `rd_blur` case `aura_box`) |
| `ICO_RD_SHADOW_MERGE` | `rd_shadow_merge.c` | 1: the shadow volumes drawn in the scene's open pass where it cleared the stencil and the count target's new-target clear left undrawn where nothing reads it before its resolve, 0: in a pass of their own and cleared, unset: the profile's (on on a tile-based GPU; no `[dev]` key; `rd_shadow_merge_ab`, `rd_shadow` case m) |
| `ICO_RD_AURA_KERNEL` | `rd_aura_kernel.c` | `gs`: the aura's read of SCENE into FEED128 with the GS's own taps instead of the box above 1x, a measurement (`[dev] aura_kernel = gs`; the picture differs) |
| `ICO_RD_VU_PREPASS` | `rd_replay_vu.c` | 0: no VU vertex pre-pass, every VU draw the old way (`[dev] vu_prepass = false`); the tests switch it with `rd__set_vu_prepass` ([RENDER.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)) |
| `ICO_RD_SCENE_SCALE` | `rd_core.c` | 1 to 8: the scene drawn at that factor of the GS size whatever the Resolution row says, said once (meant for a release candidate's runs, though every build reads it: a phone run's passes at another size tell their fill from their fixed costs; `tools/phone_run.py` sets no resolution) |
| `ICO_RD_VU_PREPASS_BATCH` | `rd_replay_vu.c` | 0: the VU pre-pass's draws one an entry and stage instead of batched (`[dev] vu_prepass_batch = false`; `rd_vubatch_ab`, `rd_vuprepass_selftest_unbatched`; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-pre-passs-batches)) |
| `ICO_RD_VU_MERGE` | `rd_replay_vu.c` | 0: every VU draw a GPU draw of its own instead of the draw merge (`[dev] vu_merge = false`; `rd_vumerge_ab`, `rd_vuprepass_selftest_unmerged`; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-draw-merge)) |
| `ICO_RD_VU_FLAT0` | `rd_vu_flat0.c` | 0: `vu_main_vs` and `vu_merge_main_vs` replaced by their twins built with `ICO_VU_FLAT0=0` (`vu_all_main_vs`, `vu_merge_all_main_vs`, also `ICO_VU_EARLY=0`: every corner computing the flat outputs and a culled triangle computed in full, the shader before both changes); unset, empty or 1: the shipped build (the planes read at the provoking corner alone); no setting (`rd_vu_flat0_ab`, `rd_vu_flat0`; [PIPELINES.md](PIPELINES.md#flat-outputs-at-the-provoking-corner)) |
| `ICO_RD_VU_SHARE` | `rd_vu_share.c` | 0 (or `off`): every VU draw keeps its original index list (no shared vertices); unset, empty or 1: the shipped behaviour (a clip-mode-none mesh draw through the record takes its mesh's shared list); no setting (`rd_vu_share_ab`, `rd_vu_share_gl`, `rd_vu_share`; [PIPELINES.md](PIPELINES.md#shared-vertices-for-clip-mode-none)) |
| `ICO_RD_VU_ZERO` | `rd_vu_zero_run.c` | 0: the zero-area cull off; 1: on without its start-up self-test (the replay tool runs none by default; its zero build made at the first need), every entry of every replay checked against the CPU's answers; unset: off until the self-test passes; the loss ladder (`ICO_LOSS_ROW`) turns it off over either; no setting (`rd_vu_zero_ab`, `rd_vu_zero_gl`, `rd_vu_zero`; [ZERO_AREA_CULL.md](ZERO_AREA_CULL.md#the-zero-area-cull)) |
| `ICO_RD_VU_ZERO_SABOTAGE` | `rd_vu_zero_run.c` | `lattice`: the zero build given a lattice half a texel off (the self-test must refuse the cull and release it); `check`: the tests' check answers from no lattice (every culled triangle differs: off for the run); `missing`: no record copied (the self-test reads no answer); `picture`: one byte of the self-test's picture without the cull altered before the compare (off for the run by the picture branch, the mark `failed`); tests only (`rd_vuprepass_selftest_zero_lattice`, `rd_vu_zero_fault`, `rd_vuprepass_selftest_zero_missing`, `rd_vuprepass_selftest_zero_picture`) |
| `ICO_VU_ZERO_MARK`, `ICO_VU_ZERO_VERSION` | `vu_zero_mark.c` (set), `rd_vu_zero_run.c` (read) | set by the platform at the start: the mark's path and the running version, written with each stage word (the mark is a record, never read to decide); a test sets the path and a version in the build folder to read what the renderer wrote (`rd_vuprepass_selftest_zero_refused`, `_zero_picture`, `_zero_switch`); no setting |
| `ICO_RD_AB` | `rd_ab_run.c` (`rd_ab.c` `rd_ab_mode_of`) | the in-play judge (its five subjects, the zero-area cull, the discard-free twins, the fast pixel build, the twins' camera rule class and the one-pass blend): `on` every replay with each attempt, `off` every replay at each one's off arm (the cull: no entry given a word, the rule stage's build without it; the twins: every pass through its *_nodual build), `alt` every replay with, without, without, with from the first (no stage needed, no trial, no verdict); unset or another word: the judge (a trial 2 s into each stage the cull had work in; the replay tool has no stage, so no trial and today's path); no setting (`rd_ab_zero_ab`, `rd_ab_zero_stop`; [ZERO_AREA_CULL.md](ZERO_AREA_CULL.md#the-zero-area-cull-timed-in-play)); also the [pre-pass](PIPELINES.md#the-pre-pass-timed-in-play) where it is timed |
| `ICO_RD_AB_FAKE_LOSS` | `rd_ab_run.c` | N: a device loss faked at the start of the run's replay N (1 the first): every trial stopped for the run, every replay from there at the off arm, logged (`rd_ab_zero_stop`); unset or 0: none; no setting |
| `ICO_RD_VU_NODISCARD` | `rd_nodiscard_run.c` | 0: the discard-free twins off; 1: on without their start-up self-test (the replay tool runs none), their modules made at the first pass that wants one and their pipelines at the next replay's start, the whole queue a batch at a time, waited for; unset: held until the self-test passes (`rd_nodiscard_ab`; [ZERO_AREA_CULL.md](ZERO_AREA_CULL.md#the-discard-free-twins)); no setting |
| `ICO_RD_VU_FASTPS` | `rd_fastps_run.c` | 0: the fast pixel build off; 1: on without its start-up self-test (the replay tool runs none), its modules made at the first pass that wants one and its pipelines at the next replay's start, waited for; unset: held until the self-test passes (`rd_fastps_ab`; [PIPELINES.md](PIPELINES.md#the-fast-pixel-build)); no setting |
| `ICO_RD_VU_FASTPS_SABOTAGE` | `rd_fastps_run.c` | `decal`: the CPU's rule does not look at DECAL, so a DECAL pass draws through the build, which reads MODULATE, and the self-test must catch it (`rd_vuprepass_selftest_fastps_sabotage`); `module`: its modules not made; no setting |
| `ICO_FASTPS_MARK`, `ICO_FASTPS_VERSION` | `fastps_mark.c` (set), `rd_fastps_run.c` (read) | set by the platform at the start: the mark's path and the version to write in it (a record, never read to decide); the tests set them by hand (`rd_vuprepass_selftest_fastps*`, `fastps_mark`) |
| `ICO_RD_ONEPASS` | `rd_onepass_run.c` | 0: the one-pass blend off; `plain` or `full`: on without its device check (the replay tool runs none), the plain class or both classes, its pipelines made in the draw, the native draws' pairs among them where the native draw is on (`rd_onepass_ab`, `rd_onepass_native_ab`); unset: the shipped behaviour (held until the check, [PIPELINES.md](PIPELINES.md#the-one-pass-blend)); no setting |
| `ICO_RD_ONEPASS_APART` | `rd_onepass_run.c` | 0: code 36's cuts and kicks drawn apart kept in two passes while the plain class is in use (`rd_onepass_apart_ab`'s arm 0, [PIPELINES.md](PIPELINES.md#the-one-pass-blend)); unset: they are admitted under the plain class where safe; no setting |
| `ICO_RD_ONEPASS_SCREEN` | `rd_onepass_screen.c` | 0: the other screen draws' and the fog's pairs left in two passes while the one-pass blend draws the VU and composites' pairs (`rd_onepass_screen_ab`'s arm 0, [PIPELINES.md](PIPELINES.md#the-one-pass-blend)); unset: the shipped behaviour; no setting |
| `ICO_RD_ONEPASS_COMP` | `rd_onepass_comp.c` | 0: the shadow composites' pairs left in two passes while the one-pass blend draws the VU pairs (`rd_onepass_comp_ab`'s arm 0, [PIPELINES.md](PIPELINES.md#the-one-pass-blend)); unset: the shipped behaviour; no setting |
| `ICO_RD_ONEPASS_SABOTAGE` | `rd_onepass_run.c`, `rd_onepass_selftest.c` | `constant`: the blend constant's alpha 127/255 in the check's arms A and C, which must differ (`rd_vuprepass_selftest_onepass_sabotage`); `cut`: the same in arm C on the code 36 frames alone, so the plain class alone is used (`_onepass_cut`); `unmade`: every one-pass pipeline taken as not made in the check, its arms not checked and no verdict (`_onepass_unchecked`); `sliver`: arm C's picture given a texel on the code 36 frames today's two passes drew nothing on, so C must differ (`_onepass_sliver`); `read`: the first frame's reference read taken as failed without a device loss, not checked and no verdict (`_onepass_readfail`); `native`: the constant's alpha 64/255 in every native draw's one-pass key, in play and in the native draw's check, so the check's one-pass arm differs (`rd_native_selftest`'s `opsabotage`) and a forced run's targets differ from two passes' (`rd_onepass_native_mutation_ab`); `comp` (`rd_onepass_comp.c`): a shadow composite taken in one pass keeps the two-pass key's factor for its alpha, so its bytes must differ (`rd_onepass_comp_sabotage`); `screen` (`rd_onepass_screen.c`, `rd_onepass_check.c`): a screen draw's or the fog's pair taken in one pass keeps the two-pass key's factor for its alpha, so its bytes must differ (`rd_onepass_screen_sabotage`), and the device check of those pairs draws its taking arm so, so both its arms fail (`rd_onepass_check_sabotage`); `provencut`: the constant's alpha 127/255 in the one-pass replay of the check's proven-cut frame alone, so that frame differs and code 36's cuts proven in front of the eye keep their two passes while arm A passes (`_onepass_provencut`); no setting |
| `ICO_ONEPASS_MARK`, `ICO_ONEPASS_VERSION` | `onepass_mark.c` (set), `rd_onepass_run.c` (read) | set by the platform at the start: the mark's path and the version to write (a record, never read to decide); the tests set them (`rd_vuprepass_selftest_onepass*`); no setting |
| `ICO_RD_PASS_JOIN` | `rd_drawjoin.c` | 0 (also `false`, `off`, `no`): the two-pass runs each drawn whole, not pass by pass after a run of the same two pipelines (`rd_drawjoin_ab`'s arm 0); unset: on; the loss ladder (`ICO_LOSS_ROW`) turns it off over either; no setting ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-two-pass-runs-drawn-pass-by-pass)) |
| `ICO_RD_WALKKEEP` | `rd_walk_keep.c` | 0: every VU pass's DrawCB filled, none kept (`rd_walk_keep_ab`'s off arm); `check`: every kept DrawCB filled again and compared, a difference counted and said once, the filled one drawn; unset or 1: on; the loss ladder (`ICO_LOSS_ROW`) turns it off over 1 and `check`; no setting ([RENDER_PERF.md](RENDER_PERF.md#the-walks-cpu)) |
| `ICO_RD_WALKKEEP_DROP` | `rd_walk_keep.c` | N: key word N of the DrawCBs' memo cleared before the look-up (the tests' mutation, `rd_walk_keep_ab`'s 14); no setting |
| `ICO_RD_WALKKEEP_SABOTAGE` | `rd_walk_keep.c` | 1: every kept DrawCB stored with a flag bit flipped, which the start's check must refuse (`rd_walk_keep_ab`); no setting |
| `ICO_RD_PASS_JOIN_SABOTAGE` | `rd_drawjoin.c` | `drop`: the first held alpha pass of every stretch not drawn, a picture `rd_drawjoin_ab` must catch; no setting |
| `ICO_RHI_BIND_JOIN` | `rhi_bind_cache.c` | 0 (also `false`, `off`, `no`): one `vkCmdBindDescriptorSets` a set, not consecutive changed sets in one call (`rd_drawjoin_ab`'s arm 0); `sabotage`: on, and a draw's call of two sets or more from slot 0 gives slot 0's dynamic offsets as 0, a picture `rd_drawjoin_ab` must catch; unset: on; the loss ladder (`ICO_LOSS_ROW`) turns it off; no setting ([RHI.md](RHI.md#the-bind-cache)) |
| `ICO_RD_VU_NODISCARD_TRACE` | `rd_nodiscard_selftest.c` | `1`: the clipper check's trace, per case: its draw as the replay set it up (the draw word, the drops' mode, its mesh's facing, the clip mode: `rd_replay_vu.c` `rd__vu_trace`), the culler's reasons (`rd__vis_why`), each triangle's corners' h and facing computed on the CPU (`vu1ref_region_facing`) with the fate the draw's flags give, and the pass's state once (`rd_vuprepass_selftest_nodiscard*`); no setting |
| `ICO_RD_RATECARD` | `rd_ratecard_run.c` | `1`: the rate card runs without a results file (the game's `ICO_RATECARD_FILE`) and without its 1.5 s budget (lavapipe draws on the CPU): `rd_ratecard_*` ([RENDER_PERF.md](RENDER_PERF.md#the-rate-card)); no setting |
| `ICO_RD_RATECARD_SABOTAGE` | `rd_ratecard_run.c` | `end`: the start ends inside the rate card (exit 87) after its file says `measuring`, as a hang there would (`rd_ratecard_end`); `lost`: the device taken as lost inside it (`rd_start_lost_inside`); no setting |
| `ICO_GL_FAKE_CLOCK_STEP=<ms>,<n>[,<k>]` | `gl_device.c` | the time OpenGL gives steps by ms (under 0 back) in the n-th slot read that has stamps, from its k-th stamp on (0: the first), and stays there (`rd_clock_step`); no setting |
| `ICO_GL_FAKE_LATE_COMPILE_MS=<ms>` | `gl_warm.c` | the OpenGL device taken as a virtual one that compiles at a program's first draw: every pipeline drawn with once when made, each program pair's first held for ms (`rhi_gl_first_draw`, `rd_first_draw_*`); `ICO_GL_FAKE_FIRST_DRAW_BLOCK_MS=<ms>`: the draw's call itself takes ms; `ICO_GL_FAKE_DUAL_KEPT=1`: such a device's refusal of several targets under a kept dual-source blend |
| `ICO_RATECARD_FILE`, `ICO_RATECARD_VERSION` | `diag_host.c` (set), `rd_ratecard_run.c` (read) | set by the platform at start: the rate card's results file (`logs/ratecard.txt`) and the version its key holds; the tests set them to a file and a version of their own |
| `ICO_CHECKS_FILE` | `ratecard_env.c` (set), `rd_check_record.c` (read) | set by the platform at start: the start-up self-tests' record (the user folder's `checks.txt`), keyed with `ICO_RATECARD_VERSION`; unset (the tests' tools), every self-test runs; `rd_check_record_runs` sets it to a file of its own |
| `ICO_RD_VU_NODISCARD_SABOTAGE` | `rd_nodiscard_run.c` | `empty`: the clipper check's first case moved off the frame, so it draws nothing and the check must say not clean (`rd_vuprepass_selftest_nodiscard_empty`); `unmade`: every twin the clipper check's frames ask for taken as not made, its retry's too, so the check must say not checked, never not clean (`rd_vuprepass_selftest_nodiscard_unchecked`); `clipper`: the clipper check's first case's picture through the twins with one byte altered, so the check must say not clean (`rd_vuprepass_selftest_nodiscard_clipper`); `alpha`: the CPU's proof does not look at the alpha test, so a pass whose test can fail draws through a twin and the self-test's pictures differ (`rd_vuprepass_selftest_nodiscard_sabotage`: off for the run, released, the mark `failed`); `module`: the twins' modules not made |
| `ICO_RD_VU_NODISCARD_CLIPPER` | `rd_nodiscard_run.c` | `clean`: the discard-free twins' clipper check's verdict taken as clean whatever it measures (logged with what it measured; under `ICO_RD_VU_NODISCARD=1` without the self-test, the verdict from the start): `rd_vuprepass_selftest_nodiscard_clean` and `rd_nodiscard_clean` (lavapipe measures not clean) ([ZERO_AREA_CULL.md](ZERO_AREA_CULL.md#the-discard-free-twins)); no setting |
| `ICO_NODISCARD_MARK`, `ICO_NODISCARD_VERSION` | `nodiscard_mark.c` (set), `rd_nodiscard_run.c` (read) | set by the platform at the start: the mark's path and the version to write in it (a record, never read to decide); the tests set them by hand (`rd_vuprepass_selftest_nodiscard*`, `nodiscard_mark`) |
| `ICO_RD_VU_COMPACT` | `rd_vu_compact.c` | 1 (or `on`): the index compaction wherever the record is written by compute dispatches, whatever the class's define; 0 (or `off`): off; unset: `RD_VU_COMPACT_ARM_DEFAULT` on the Mali-G52 (by its device name; 0: the first form left every 3D picture unfinished there, and its own form lost the graphics device in the start-up self-tests, issue 179) and `RD_VU_COMPACT_DEFAULT` on the PowerVR D-Series DXT-48-1536 (1), the start-up self-test deciding (one that never ran: off), off by default on every other device (lavapipe: the rows set 1); no setting (`rd_vu_compact_ab`, `rd_vuprepass_selftest_compact*`; [PIPELINES.md](PIPELINES.md#the-index-compaction)) |
| `ICO_RD_VU_AUDIT` | `rd_vu_audit.c` | 1: the VU record path's bounds audit: every recorded command's slots and index values, the index compaction's lists read back after their fence and every draw of the record's fourth plane checked on the CPU, one line a violation (`rd: VU audit: violation: ...`, the first 32) and the run's line at the replay tool's `--stats` (`rd: VU audit: ... N violations`), a line a render pass and the worst pass's of the Arm estimate (`rd: VU audit: pass: ...`, `rd: VU audit: worst pass: ...`: the indexed VU draws' index ranges summed, at 164 and 64 bytes a vertex, against Mali's 180 MB region); the picture unchanged (`rd_vu_audit`) |
| `ICO_RD_PLAIN_AB` | `rd_plain_ab.c` | 1: the plain path's CPU evaluation against the GPU's record: every prelit vertex and triangle the pre-pass records evaluated on the CPU (`rd_plain_eval.c`, `rd_plain_tri.c`, `rd_plain_rule.c`) and its record words (the vertex's twelve, the triangle's slots A and B, slot C's lanes under the tick cameras) compared with the record read back after its fence; the run's line at the replay tool's `--stats` (`plain path A/B: V prelit vertices ... D of W words differ (...) ... the gate (RD_PLAIN_EXACT 1: every word the same): pass`); the picture unchanged (`rd_plain_eval_ab`; [PIPELINES.md](PIPELINES.md#the-plain-path)) |
| `ICO_RD_RECORD_CHECK`, `ICO_RD_FAKE_RECORD_CHECK` | `rd_plain_ab.c` | `ICO_RD_RECORD_CHECK=<n>`: the in-play record check ([PIPELINES.md](PIPELINES.md#the-plain-path)) in any build, n replays apart from the first with a pass T (0: off; a release candidate's default is every 45th from the 30th); `ICO_RD_FAKE_RECORD_CHECK=first` (`=again`): the check's first (second) read takes its vertices a record slot on, so the line must report words apart (a change) |
| `ICO_RD_PLAIN_DRAW`, `ICO_RD_PLAIN_DRAW_MAX` | `rd_plain_draw.c` | 1: the recorded prelit mesh draws drawn from the CPU's corners through `plain_corner_vs` (the plain path's draw); count: drawn through the record, the same draws counted; `_MAX=N`: only the process's first N such draws, the Nth's place logged (`plain draw: draw N-1 ...`); the run's line at the replay tool's `--stats` (`plain draw: on: D draws ...`, `plain draw: counted: ...`) (`rd_plain_draw_ab`; [PIPELINES.md](PIPELINES.md#the-plain-path)) |
| `ICO_RD_NATIVE_DRAW`, `ICO_RD_NATIVE_DRAW_MAX`, `ICO_RD_NATIVE_SELFTEST_SABOTAGE`, `ICO_RD_NATIVE_TWICE`, `ICO_RD_NATIVE_SPLIT_EXACT` | `rd_native.c`, `rd_vu_native_arm.c` | 1: the prelit mesh draws (codes 34 and 36, code 32 proved inside the region window, no hide or later mark) drawn from the meshes' own streams through `vu_native_prelit_vs` and the pixel shaders' no-planes builds, code 36's batch once or, where that could pass the gate, its cut and kick draws in the exact cut form (the native draw), forced on whatever its start-up check says; unset: the device table's `NATIVE_DRAW` (the row `mali`), else the build's default, on in a release and a release candidate alike, held until its start-up check passes; 0: off; held: on, every native draw held until its start-up check passes and the path off for the run when it fails (as the build's default without the word); count: drawn through the reference path, the same draws counted; `_MAX=N`: only the process's first N such draws, the Nth's place logged (`native draw: draw N-1 ...`); the run's line at the replay tool's `--stats` (`native draw: on: D draws ...`, `native draw: counted: ...`) (`rd_native_ab`; [PIPELINES.md](PIPELINES.md#the-native-draw)); `_SABOTAGE=missing`: the start-up check's native replay leaves a case out (`rd_native_selftest`); `ICO_RD_NATIVE_TWICE=1`: code 36's one fused draw refused on every command (`forced` among its verdicts), so the two-draw form and its uncut runs draw (`rd_native_ab`'s and `rd_native_selftest`'s twice runs); `ICO_RD_NATIVE_SPLIT_EXACT=1`: code 36 of an alpha-test split drawn a batch at a time, the reference's pass order (`rd_native_ab`'s splitexact runs) |
| `ICO_RD_NATIVE_SHARE` | `rd_native_share.c` | 0 (or `off`): the native draw's shared vertices of the skinned and later-marked meshes off (each corner its own value, the native draw as before them; `rd_native_share_ab`'s own-value runs, `rd_vu_share_native_off`, `rd_native_selftest`'s share-off run); 1: kept on whatever the start-up check says; unset: asked for wherever `ICO_RD_NATIVE_DRAW` is set (and by the device table's `NATIVE_SHARE` without it). `ICO_RD_NATIVE_SELFTEST_SABOTAGE=share`: the start-up check's second native replay (the frame again with them off) changed by a byte, so the check turns them off for the run (`rd_native_selftest`; [NATIVE_DRAW.md](NATIVE_DRAW.md#shared-vertices-of-the-skinned-and-later-marked-meshes)) |
| `ICO_RD_NATIVE_ROUND_FAKE` | `rd_native_round.c` | a fake device's blend rounding for the native draw's start-up check: `down`, `nearest`, `level` or `other` for both of its replays, or `<reference>,<native draw>`: the cells it reads back to measure the rounding replaced by the values that kind gives (to nearest an exact half up, within a level the level above wherever the exact value is not whole, otherwise one sample a level under the GS's floor), so the order cases' bounds are computed in that arithmetic (never under the GS arithmetic's; a blend of neither kind is held to the GS arithmetic's); `unread` treats the read as failed (a device whose rounding cannot be measured); the line says `(faked by the tests' ICO_RD_NATIVE_ROUND_FAKE=...)` (`rd_native_round_selftest`; [NATIVE_DRAW.md](NATIVE_DRAW.md#the-blends-rounding)) |
| `ICO_RD_VTX_POS` | `rd_vtx_pos.c` | 0 (or `off`): the native draw's position-only stream and its grids' shared vertices off (the whole vertex read, each grid corner its own value; `rd_native_vtxpos_ab`'s whole-vertex runs, `rd_vtx_pos_off`); 1: kept on whatever the start-up check says; `sabotage`: kept on with every mesh's position copy written one vertex on and every grid value a neighbour's (`rd_native_vtxpos_sabotage`); unset: asked for wherever `ICO_RD_NATIVE_DRAW` is set (and, without it, wherever the native draw is on: the device table's `NATIVE_VTXPOS`, which no row sets, or the build's default, on in a release too). `ICO_RD_NATIVE_SELFTEST_SABOTAGE=vtxpos`: the same writes, not forced, so the start-up check's replay with them on differs and they are off for the run (`rd_native_vtxpos_selftest`) |
| `ICO_RD_PLAIN_WORKERS` | `rd_plain_draw.c` | N: the plain draw's evaluation on N worker threads (at most 4; 0: on the render thread), in place of the count it takes by itself (every hardware thread but two) ([PIPELINES.md](PIPELINES.md#the-plain-path)) |
| `ICO_RD_PLAIN_CAPTURE` | `rd_plain_draw.c` | a path: the plain draw's commands of the first replay written there (each command's words, stream, marks, index range and draws) for the CPU cost test (`rd_plain_cost`, `rd_plain_cost_file`) |
| `ICO_RD_VU_COMPACT_SABOTAGE` | `rd_vu_compact.c` | 1: the keep stage writes every triangle as a filler, so the start-up self-test with the compaction fails and refuses it (`rd_vuprepass_selftest_compact_refused`); `lists`: the Mali-G52's form's lists the CPU writes first written one triangle off (each triangle as the next one's), so its own test's lists' check finds values neither the CPU's nor a filler (`rd_vuprepass_selftest_compact_mali_lists`); `readback`: one filler of its own test's read-back taken back to its corner 0, so the check finds a filler store lost (`rd_vuprepass_selftest_compact_mali_readback`); `unchecked`: its own test's lists never copied back, so the test says not checked and removes its mark (`rd_vuprepass_selftest_compact_mali_unchecked`) |
| `ICO_COMPACT_MARK`, `ICO_COMPACT_VERSION` | `compact_mark.c` (set), `rd_vu_compact.c` (read) | set by the platform at the start: the mark's path and the version to write in it (a record, never read to decide); the tests set them by hand (`rd_vuprepass_selftest_compact_mali*`, `compact_mark`) |
| `ICO_RD_VU_COMPACT_ARM` | `rd_vu_compact.c` | 1: the index compaction takes the Mali-G52's class (`RD_VU_COMPACT_ARM_DEFAULT`, 0: off by default) on any device, and with it the class's form, the lists written by the CPU first, where `ICO_RD_VU_COMPACT=1` runs it (lavapipe: `RhiLimits.vendorId` and the device name are the device's own, which `ICO_VK_FAKE_VENDOR` does not change; `rd_vuprepass_selftest_compact_mali_default`, `rd_vu_compact_ab`'s `mali` profile, `rd_vu_compact_play`); `form`: the same class with its default taken as on, so its own start-up test runs as it would on the phone were the define 1 (`rd_vuprepass_selftest_compact_mali` and its `_lists`, `_readback`, `_stamps`, `_unchecked`, `_marked` siblings) |
| `ICO_RD_ATTEMPTS_FAKE_LOST` | `rd_vuprepass_selftest.c` | 1: the graphics device taken as lost before each attempt's start-up self-test (the zero-area cull's, the discard-free twins', the fast pixel build's, the one-pass blend's): each skipped with the loss's words, none tried, none of their marks written (`rd_vuprepass_selftest_attempts_lost`) |
| `ICO_RD_STORE_PLAN` | `rd_profile.c`, `rd_store_plan.c` | 0: every depth store kept (`[dev] store_plan = false`); 1 the store plan (the default); `all`: every depth store dropped, a wrong plan for `rd_store_plan_ab` ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-store-plan)) |
| `ICO_RD_STORE_POISON` | `rd_store_plan.c` | 1: a depth or stencil load the store plan leaves undefined clears to 0.5 and 0x5A instead, and the shadow count's colour load it drops clears the colour to 0x5A, the garbage a tile-based GPU may leave (`rd_store_plan_ab`, `rd_shadow_test` case p) |
| `ICO_RD_HEALTH_FAKE` | `rd_health_live.c` | `selftest`: every record collected inside the index compaction's start-up self-test reads as one with its stamps unwritten (the GPU's own sign of a reset), so that self-test fails and refuses the compaction (`rd_vuprepass_selftest_compact_stamps`); `play`: every record with VU draws collected outside the self-tests reads so, so the index compaction's Mali-G52 form is turned off in play and its mark written failed (`rd_vu_compact_play`); any other value is said and ignored. No setting |
| `ICO_RD_FAKE_MERGE_FAIL` | `rd_pipeline.c` | 1: the first pipeline made with a draw merge build is destroyed and kept as failed, as a build the driver refused; the merge goes off from the next replay (`rd_vumerge_fallback`; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-draw-merge)) |
| `ICO_RD_VU_FUSE` | `rd_replay_vu.c` | 0: code 36's kick draws under their own pipelines instead of the fused scissor pair (`[dev] vu_fuse = false`; `rd_vufuse_ab`; [VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-fused-scissor-pair)) |
| `ICO_RD_VU_SKIN_CHECK` | `rd_vu_skin_check.c`, `vk_device.c` | unset: the skinned draws' bone-block check on only on an Adreno with a window; 0 (`false`, `off`, `no`): off (`[dev] vu_skin_check = false`); 1 (`true`, `on`, `yes`): on on any device, headless or not (`[dev] vu_skin_check = true`; `rd_vu_skin_check_robust`); 2: every skinned command of every replay (`rd_vu_skin_check_ab`); the device enables `VK_EXT_pipeline_robustness` only where the check can run ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)) |
| `ICO_RD_VU_SKIN_SABOTAGE` | `rd_vu_skin_check.c` | `A`: the check's own probe reads the bone at VU address A as zeros, the draw's bytes right (H1's form); `A,ring`: the bone zeroed in the ring after the check kept the bytes, the draw and the probe both reading zeros (H2's form) (`rd_vu_skin_check_probe`, `_ring`, `rd_vu_skin_check_163`; [VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)) |
| `ICO_RD_CULL` | `rd_vis.c` | `off` (or 0): every scene draw replayed; `full` (or 2, `true`; the default on an immediate-mode GPU, `frustum` is the default on a tile-based profile): `frustum` with list 0's occlusion test; `frustum` (or 1): a mesh, skinned or grid command of lists 0 to 10 wholly off its target or behind the eye replayed as an `RDC_NOP`; `full`: list 0's occlusion test too, a mesh or grid draw of list 0 wholly behind the depth the opaque draws before it wrote replayed as an `RDC_NOP` (`rd_vis_hiz.c`) (`[dev] cull`; `rd_cull_ab`; the replay tool's `--cull`, and its `--occlusion` sets 0; [CULLING.md](CULLING.md#culling)) The glow's fixture lists replay a lamps room with `off` (their `nocull` word: [TESTING_FIXTURES.md](TESTING_FIXTURES.md#a-lists-own-properties)); `rd_glow_cheap_ab`'s count run sets `ICO_RD_FX_PLAN=0` and `ICO_RD_CLEAR_CARRY=0`, its before run the second |
| `ICO_RD_CULL_HIZ_TRIS` | `rd_vis.c` | under `ICO_RD_CULL=full`: the occluder triangles a picture rasterises into the occlusion test's record, the largest screen boxes first (a count up to 1000000, 0 none; default 12000; the stats line's `past the budget`; [CULLING.md](CULLING.md#culling)) |
| `ICO_RD_CULL_HIZ_FAST` | `rd_vis.c` | `0` (or `off`): the occlusion test's collect without its shortcuts (no batch or triangle screen box before the vertex pass, no verdicts handed to the walk, no scan memo, no collect cache): the plain pass, a comparison; the same occluders either way (read at `rd__vis_init`; `rd_vis_hiz`, `rd_vis_hiz_corpus`; [CULLING.md](CULLING.md#culling)) |
| `ICO_RD_CULL_HIZ_CHECK` | `rd_vis.c` | `1`: with the fast collect, every triangle it leaves and every collect cache hit worked out in full as well, a difference counted (`rd_replay_tool --stats`'s `stats: cull occlusion cost: ... check: N checked, W wrong`; `rd_vis_hiz`, `rd_vis_hiz_corpus`) |
| `ICO_RD_CULL_RANGE` | `rd_vis.c` | `0` (or `off`): a draw of part of a mesh is tested with the whole stream's box alone, not its batches' box (a comparison; read at `rd_init`; [CULLING.md](CULLING.md#culling)) |
| `ICO_RD_CULL_BATCH` | `rd_batch_cull.c` | `0` (or `off`): the batches of a kept mesh command are not tested one by one, the command drawn whole (a comparison; [CULLING.md](CULLING.md#culling)) |
| `ICO_RD_PRESENT_SCENE` | `rd_present_scene.c` | 1: the present from SCENE on (the reduction not drawn where only the present reads DISPLAY), 0: off; unset: the default (on where a row of the device table sets `PRESENT_SCENE`, which none does, else `RD_PRESENT_SCENE_DEFAULT` 0; off on a start after a lost one, `ICO_LOSS_ROW`); the A/B's switch, no config key (`rd_present_scene_ab`; [RENDER_POST.md](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)) |
| `ICO_RD_REDUCE_NEAREST` | `rd_present_scene.c` | 0: the reduction's textured sprite read by the GS's linear filter even at one SCENE texel a DISPLAY texel at a whole offset (the A/B against the default); unset or 1: read by nearest there (`rd__reduce_one_texel`), the open border's strips linear; no config key ([RENDER_POST.md](RENDER_POST.md#the-present-from-scene-off-by-default-until-measured)) |
| `ICO_RD_CONSTANT_READS` | `rd_const_read.c` | 0: a post sprite whose source target holds only its last clear reads the target as before instead of being drawn in the clear's colour (`[dev] constant_reads = false`; `rd_constant_reads_ab`; [WORK_BUFFERS.md](WORK_BUFFERS.md#a-cleared-source-read-as-its-colour)) |
| `ICO_RD_NO_SPRITE_PLANES` | `rd_screen_planes.c` | 1: the sprite planes builds off for the run, the screen-prim triangles through the plain sprite builds, as `[dev] pipeline_skip` makes it on a device whose driver stopped creating them (issue 161; `rd_noplanes_ab`; [WORK_BUFFERS.md](WORK_BUFFERS.md#without-the-sprite-planes)) |
| `ICO_RD_PERF_LIST_STAMPS` | `rd_perf.c` | 0: no list or effect timestamp (`[dev] perf_list_stamps = false`); `rd_perf_test` switches it with `rd__set_perf_list_stamps` ([RENDER.md](RENDER_PERF.md#the-per-pass-timing)) |
| `ICO_RD_PERF_PASSES` | `rd_perf.c` | 1: every replay timed pass by pass (`[dev] perf_passes = true`; the window writes `ico-pc-passes.csv`); `rd_perf_test` and the replay tool's `--pass-times` switch it with `rd__set_perf_passes` ([RENDER.md](RENDER_PERF.md#the-per-pass-timing)) |
| `ICO_RHI_BACKEND`, `ICO_VK_DEVICE`, `ICO_D3D12_ADAPTER` | `rhi_backend.c`, `vk_device.c`, `d3d12_device.c` | pick the backend, the Vulkan device, the D3D12 adapter (`warp`) |
| `ICO_FIXED_CLOCK` | `clock.c` | the wall clock fixed at 2002-01-01 unless `0` |
| `ICO_GALLERY_PLAY` | `gallery.c` | a play script for the music gallery |
| `ICO_UI_POPUP_TEST` | `ui_host.c` | the test popup at [Main tick](ARCHITECTURE.md#terms) 100 and every 150 ticks after (`[dev] popup_test`) |
| `ICO_START_STAGE` | `ico2/common/src/debug.c` (`debug_TryToGetStartStage`), `gamestate.c` | `[dev] start_stage` handed over: a stage 2 to the disc's last (105 on the European disc, 103 on the 104-row discs, 102 on the June 2001 demo: `ico_region_start_stage`) to start in, which suspends achievements; another value logs `start_stage N refused` |
| `ICO_RD_SHOT_LATE=0` | `rd_present.c` | the state picture read with a wait at its present, not later (`rd_shot_late.h`): `rd_present`'s reference |
| `ICO_RD_FAKE_READ_MS=60` | `rd_present_parts.c` | each read of the GPU's memory, and OpenGL's copy of the state picture into a buffer, that many ms longer (`rd_shot_thread_gl`) |
| `ICO_GL_FAKE_READ_LATER=1` | `gl_compile.c` | without a compile thread, its read of the state picture made on the calling thread at the second look (`rd_present`'s case) |
| `ICO_TTY` | `kernel_host.c` | the game's `scePrintf` to stdout |
| `ICO_FMV_DECODE` | `movie.c` | 0 skips decoding in any build; the timing is unchanged |
| `ICO_RD_DUMP_EVERY`, `_DIR`, `_INTERP`, `_FROM` | `rd_core.c` | the frame dumps `ico-pc.ini` hands to rd |
| `ICO_VU_REF_AT` | `rd_replay_tool.c` | the kicked triangles containing a GS point |
| `ICO_BOOT_DUMPS`, `ICO_BOOT_OLD` | `rd_boot_present_test.c` | the start-up dumps (the folder when no argument is given), and `ICO_BOOT_OLD=1` for dumps whose frames 118 to 120 draw stage 1 |
| `ICO_DUMPS`, `ICO_SWEEPS`, `ICO_COVERAGE_CORPUS`, `ICO_COVERAGE_DIR`, `ICO_REPLAY_LOCK` | the gate tools | the dump list, the aspect sweeps (`native_frame_gate_b`, local only), the corpus list (`coverage_corpus`, local only), the coverage state, the lock |
| `ICO_FIXTURE_SOURCES` | `rd_fixture_tool selfcheck-dir` (`rd_fixtures_selfcheck`) | the developer's folder of the dumps the fixtures were made from; unset: the window check skips ([TESTING_FIXTURES.md](TESTING_FIXTURES.md#the-checks)) |

**Running the storage tests on a lavapipe with the interlock (no root).** The CI runners' Mesa 25.2 lavapipe has the fragment shader interlock, so `rd_pixel_storage`, `rd_fog_storage`, `rd_present_storage`, `rd_replay_tool_pass_merge` and `rd_blend_selftest_moltenvk_storage` run the exact storage path there (banner `blend exact (interlock)`); a lavapipe before 25.2 keeps the fixed-function blend and passes without exercising it. To reproduce on a machine with an older Mesa: download from snapshot.debian.org the trixie-backports `mesa-vulkan-drivers` and `mesa-libgallium` 25.2.6-1~bpo13+1 `.deb`s (into `build-host/tmp/lvp-interlock/deb/`; sid's 26.x needs a newer glibc), `dpkg-deb -x` both into `build-host/tmp/lvp-interlock/root`, copy `root/usr/share/vulkan/icd.d/lvp_icd*.json` and rewrite its `library_path` to the extracted `root/usr/lib/x86_64-linux-gnu/libvulkan_lvp.so`, then run the test from its build directory with `ICO_RD_BLEND=storage VK_ICD_FILENAMES=<that json> LD_LIBRARY_PATH=<root>/usr/lib/x86_64-linux-gnu` (the log's `blend:` line names the mode in force).

`grep -rn 'getenv("' port/` and `grep -a -rn 'getenv("' ico2/` list the rest (the game sources
read `ICO_START_STAGE`, `ICO_SWITCH_TO`, `ICO_SWITCH_AT` and `ICO_HEAP_ASAN_FREE`).

## F12 dumps and the replay tool

In the [window build](ARCHITECTURE.md#terms) F12 writes an `.rddump` of the last closed frame, a PNG
of the whole DISPLAY frame and a PNG of the picture as [presented](ARCHITECTURE.md#terms) into the
[user folder](ARCHITECTURE.md#terms)'s `dumps/`, then puts the dump, the tick before's dump
(`-prev.rddump`, `rd_dump_prev_frame`) and a copy of the log into `frame-<time>-v<vsync>.zip` and
deletes the loose dumps (`rd_replay_tool frame.zip out.png --interp T frame.zip` replays a picture
between them). When the next present is drawn between the two ticks, the frame it drew follows as
the zip's third `.rddump`, `frame-<time>-v<vsync>-blended.rddump` (`rd_dump_blended_arm`): unzipped,
`rd_replay_tool frame-<time>-v<vsync>-blended.rddump out.png` replays that present as drawn, with
no `--interp`, so a picture only the device drew can be told from the tool's own rebuild; the zip
exists because issue trackers refuse
`.rddump` attachments (`port/platform/hotkeys.h`, `ico_frame_dump_paths`, `ico_frame_present_path`;
`port/platform/dump_zip.h`, `ico_frame_dump_zip`). F11 makes the stats lines come every second for
30 s (`port/platform/hotkeys.h`, header comment).

Shift+F12 in photo mode is the aspect sweep: the paused frame re-rendered at 4:3, 16:9, 32:9, 48:9
and 60:9 into `sweep-<time>.zip`, holding `<aspect>.rddump` and `<aspect>.png` for each with the
4:3 member first, so the replay tool, which takes a zip's first `.rddump`, replays it
(`port/platform/dump_zip.h`, `ico_sweep_zip`, `ico_sweep_aspect_name`). The aspect tokens are the
ones `native_frame_check.py gate-b` reads.
`[dev] dump_every = N` writes every Nth frame ([PLATFORM.md](PLATFORM.md#hotkeys-and-dump-zips)).

**The blended present's frame.** `--interp` is the tool's own blend of the two ticks, so a fault
only the device's present shows (issue 163's sliver, absent from lavapipe's rebuild of the same
pair) needs the frame the device drew. F12 arms `rd_dump_blended_arm` (`port/render/rd.h`) with
`<name>-blended.rddump` when its zip holds the tick before; the next `rd_present` takes the arm. A
present drawn between two ticks (alpha below 1, not a keep frame) writes the frame it drew,
`rd__interp_frame`'s copy of the tick with the blended blocks, bones and streams (its scratch
meshes) and the ticks' cameras (dump version 14), through `rd__dump_frame` after the present, so
the write is not in the picture's time; a present at alpha 1 or of a keep frame is the tick's own
picture and writes nothing (`port/render/rd_interp.c` (`rd_present`, `blendedDumpTake`)); an arm no
present takes expires with nothing written (`blendedDumpExpire`). `rd:
dump: the blended present of frame F at alpha A written to <path>` follows, and the window's pump
moves the file into the zip ([DISPLAY.md](DISPLAY.md#hotkeys-for-pictures)). It is an ordinary dump.
What the presenter holds outside a dump (FEED_HELD, DISPLAY_HELD and WORK3_HELD, the glow a
tick's later presents paste) starts empty in the tool, as for every dump, so a later present's
pasted glow is missing from the replay; the geometry is the device's. `--save-blended DUMP` (with
`--interp T PREV`) writes the tool's frame between two dumps with the same writer after its
replay, which `rd_replay_tool_save_blended` checks against the `--interp` run byte for byte.

The dump format is `port/render/rd_dump.c`'s header comment, and the replay tool's options are
listed in [RENDER.md](RENDER.md#dumps-and-the-replay-tool). For tests the useful ones are
`--pass-dump DIR` (every named target from one run), `--occlusion` with `--nop @FILE` (the
hidden-draw measurement and the replay without the hidden draws; `tools/occlusion_corpus.py` runs
them over `tools/occlusion_corpus.txt` with `--stats --gpu-repeat K`, under the replay lock it takes
for each run, and writes the report and the culling gate's verdict, [CULLING.md](CULLING.md#culling)), `--list --no-device` (the commands without a
GPU), `--present WxH`, `--aspect`, `--enhanced`, `--aa`, `--interp T PREV` and with it
`--save-blended DUMP` (the frame between the two written as F12's blended present's frame)
(`port/render/tools/rd_replay_tool.c`, usage).

### The culler over the corpus, and the phone's logs

`tools/cull_corpus.py` ([CULLING.md](CULLING.md#culling)) runs `rd_replay_tool --stats --gpu-repeat K
--time K` under `--cull off`, `frustum` and `full` for every dump of `tools/occlusion_corpus.txt`
and `tools/native_frame_dumps.txt` that is here (Original 4:3, Enhanced 4:3 2x, and Enhanced 2x at
the dump's own aspect for a dump wider than 4:3), and `--occlusion` once, under the replay lock for
each run. The report `build-host/tmp/v0101/evidence/perf/cull.md` has a row a dump and setting
(scene draws, skipped and its share, list 0's GPU median and the CPU walk by mode, the culler's own
ms, the share hidden for any reason and what the skip leaves of it, the largest reasons a command
was replayed), the reasons summed, the medians and one verdict line; `--selftest` parses built-in
sample lines. `tools/cull_log_compare.py BASELINE.log NEW.log` (or `--pair ROOM=BASELINE:NEW`, once
a room) prints the 10 s lines' medians of the `cull:` piece, list 0's GPU ms, the render thread's
walk and CPU ms and their change; `--selftest` as above.

### Replaying a phone's loss dump as the phone drew it

A loss dump from a phone (`loss-*.zip` in its report zip) replays on lavapipe with the phone's
drawing settings forced, so the commands are the ones its renderer recorded (issue 123's two
Adreno 740 hangs replayed this way with the validation layer on: 0 messages):

```
ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DYNAMIC=1 ICO_GPU_ROBUST=1 ICO_RD_FOG_PATH=copy \
ICO_RD_DATE_PATH=snapshot ICO_RD_STORE_PLAN=0 ICO_RD_BLUR_FOLD=1 ICO_RD_UINT_VIEW=0 \
ICO_RD_FX_DST_LOCAL=0 ICO_RD_SHADOW_ONE=0 ICO_RD_VU_PREPASS=0 \
VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json ICO_VK_VALIDATION=1 \
rd_replay_tool loss.zip out.png --enhanced --resolution 3x --full-height --full-pixel \
  --present 3048x2032
```

The list is issue 123's (a Qualcomm tiler, two builds); for another phone
the `rd: profile:` start line of its log says which switches its renderer ran with, the window
line its resolution and screen size (`--resolution`, `--present`), and the loss diagnostics line
whether robust access was on (`ICO_GPU_ROBUST`). `ICO_VK_VALIDATION=1` needs `VK_ADD_LAYER_PATH`
when the layer is the toolchain's, as the render tests set it. What lavapipe cannot imitate: the tiler class itself (chosen by the vendor id,
`rd_replay_tiler.c`), the phone driver's binning and shader compiler, the swapchain and present,
and frames in flight (the tool replays one frame and waits). A clean replay says the commands are
valid, not that the phone's driver runs them. The pass ring in the phone's log records what the
renderer recorded, in order, not where the GPU stopped (no checkpoint extension on Qualcomm's
driver): its last entries are the newest work given to the GPU, any of which may be the one it
hung on.

## Pad scripts, recordings and the trace

A pad script drives the pad instead of a person, in either build, through `--pad-script FILE` or
`[dev] pad_script` in `ico-pc.ini`; the [headless build](ARCHITECTURE.md#terms) also takes a
`pad-script.txt` beside the program (`port/platform/main_host.c`, `setup_pad`). Each line is `<tick> <buttons-hex> [lx ly rx ry]`:
from that [Main tick](ARCHITECTURE.md#terms) on, the pad returns the line's values until the next
line; ticks increase strictly; the buttons are the game's logical word, active high (`0x0040` Cross,
`0x0010` Triangle, `0x0800` Start, `0x1000` up, `0x4000` down, `0x8000` left, `0x2000` right); the
sticks are 0 to 255 with 128 centred (`port/input/pad_script.h`, header comment). The pad read of
tick t sees the line for tick t, and `--ticks N` stops after ticks 0 to N-1, so scripts, traces and
the tick limit share one numbering.

A pad recording ([INPUT.md](INPUT.md#recordings)) is a pad script of what the game read, so the
headless build replays a player's session with `pad_script=<the file>`; it is on by default in the
window build, in `logs/input-<time>.txt`, and off headless (`input_record=`). Its header records
the values of `video.video_mode`, `game.language`, `gameplay.mirror`, `gameplay.stick_fix`,
`gameplay.yorda_safe`, `gameplay.developer_mode`, `dev.start_stage`, `gameplay.door_fix`, `gameplay.yorda_trips`,
`video.anti_aliasing`, `gameplay.hold_type`, `gameplay.hold_type_chosen` and `gameplay.skip_opening` (the boot's ticks), the eight `variants.*` keys (the barrier's is `(unset)` until chosen), `gameplay.shadows_together`, `gameplay.zoom_type`, `gameplay.camera_reset`, `gameplay.yorda_look`, `gameplay.zoom_keep_on_cut`, `developer.keep_stage_settings`, and the native frame's width and aspect (`port/platform/sim_keys.c`
`ICO_SIM_KEYS`; `port/platform/main_host.c` `record_header`; `ico_input_record_frame_lines`).

The trace (`trace=` or `--trace FILE`) writes a header naming its columns and then one line per Main
tick after the vsync in which the tick finished: `tick vsync stage sys0 sys1 gameover gf0 .. gf12
save`, the story flags as thirteen 8-digit hex words and `save` the FNV-1a 32-bit hash of the
checkpoint save image (`port/platform/trace_host.h`, header comment). A run is a function of its
input and the vsync count
([ARCHITECTURE.md](ARCHITECTURE.md#ee-kernel-threads-semaphores-interrupts)), so the same build,
script and disc give the same trace.

## The developer build helper

`tools/dev_build.sh <worktree-or-.> <target>... [-- <ctest args>]` configures
`<worktree>/build-host/linux-x64` once with the `linux-x64` preset and `-DICO_LINK_EXE=ON` (and
`-DICO_DISC_IMAGE=/nonexistent -DICO_BASE_ELF=/nonexistent` in a worktree without `baserom/`),
builds exactly the named targets at `-j4` under a shared build lock
(`build-host/tmp/build.lock`, `ICO_BUILD_LOCK`), then runs ctest with the arguments after `--`,
failing when they select no test, and prints a one-line summary (`tools/dev_build.sh`, header).

## The audits as tests

The audits over the game sources are tools, some run as ctests on native builds (`offset_audit`,
`template_audit`: `port/test/CMakeLists.txt`; `softdouble_gate`: `port/math/CMakeLists.txt`),
`const_write_audit` on native clang builds only, and the rest in the pre-commit hook and CI; what
each refuses is in [GAME_CODE.md](GAME_CODE.md#audits). The region converter's two runs are of
that kind (pre-commit step 8, CI's `No compile-time region block in the game sources`):
`python3 -I tools/region_blocks.py --selftest` converts `tools/test/region_blocks/fixture.c` (one
block per class over a six-row table, `#elif` and three-target blocks, the later targets' nesting
shapes to four deep from upstream's BUILDING.md and TARGETS.md (the prototype inside a USA arm, the
demo inside both, the three-name negative block with the prototype's exclusion nested, `e3.c`'s
side-by-side block, a nested `#elif`), a demo arm past `LARGE_LINES`, a block holding a switch's
first label, a six-argument `LN`, the deny-listed forms, both kinds of switch, a twin) and compares
it, the report and the bit rows with the files beside it, checks the full and the used-forms
`region.h`, `rename` for kor on jpn and for three rows on pal (`rename_pal_expected.c`), the parser
to `MAX_DEPTH` and a block no row compiles, then compiles the result with `gcc -fsyntax-only`
against the generated header under each row's macro; `python3 -I tools/region_blocks.py check` holds `ico2/` and `sce/` to the
region rules and the region glue and exits 0, 2 (raw blocks remain, all hand items; the hook
warns, CI fails) or 1 (a rule broken) ([GAME_CODE.md](GAME_CODE.md#regions)). Other tests check generated files and
tables: `layout_asserts` (a program compiled from the generated asserts), `layout_asserts_fresh`,
`font_audit`, `font_subset_arimo` (`tools/subset_font_arimo.py --check`: Arimo's recorded code
points are the tool's ranges and the community translations' characters, its cmap the recorded
ones and, with fontTools 4.63.0 and the download, the committed file byte for byte the tool's
output), `font_subset_ja` (`tools/subset_font_ja.py --check`: the Japanese font's recorded
code points are the tables', its cmap the recorded ones and, with fontTools 4.63.0 and the
download from `tools/fetch_deps.sh`, the committed file byte for byte the tool's output),
`font_subset_ko` (`tools/subset_font_ko.py --check`, the same for the Korean font),
`font_subset_zh` (`tools/subset_font_zh.py --check`, the same for the Chinese font) and
`content_table_chains`, `content_table_chains_jpn` (`--version jpn`: the Japanese disc's boot
ELF, tables and groups) and `content_table_chains_kor` (`--version kor`; `port/test/CMakeLists.txt`),
`unused_content_audit_<disc>` for the seven discs (`tools/unused_content_audit.py --slug <disc>
--check`: the disc's section of [UNUSED_CONTENT_AUDIT.md](UNUSED_CONTENT_AUDIT.md) is what the image
and its boot ELF give; skipped, 77, without the image; the section is regenerated by the tool's
`--write`, never by hand),
`data_desc_fresh` (with the audit of MotionDef's bit reads), `tables_manifest`,
`tables_manifest_jpn` and `tables_manifest_kor`, `ee_layout_fresh_jpn`, `ee_layout_fresh_kor`, `ee_layout_fresh_ntsc`, `ee_layout_fresh_aug6` and `ee_layout_fresh_jun26` (each disc's `ee_layout` file is what its recorded upstream revision gives),
`data_desc_fresh_ntsc`, `data_desc_fresh_aug6` and `data_desc_fresh_jun26` (`gen_data_desc.py --check --version ntsc|aug6|jun26`: the USA, August 2001 and June 2001 sets, written before `config/regions.txt` lists their rows, are what the table with the pending rows up to each gives; [DATA.md](DATA.md#the-usa-discs-set), [DATA.md](DATA.md#the-august-2001-preview-discs-set), [DATA.md](DATA.md#the-june-2001-magazine-demos-set)), `data_map_selftest` (`gen_ee_layout.py --selftest`: the version-block readers and `record_map`'s rules on a made-up record, each map row with and without it: a moved bit-field copied from the disc's bit, a shorter array with its `default ... =0` row, a wider integer with its `narrow` row, a missing field's default, a host-only field the disc lacks left to the record clear, a `rename` row (a field under another name) and a scalar array gathered from separately named fields, an unsigned bit-field held narrower, and the error for each row taken away, for a rename of some elements only and for a row that settles nothing; [DATA.md](DATA.md#the-map-rows))
(`port/data/CMakeLists.txt`), and the package staging (`package_textures`,
[PACKS.md](PACKS.md#tests)).

`texture_catalog` runs `tools/test/texture_catalog_test.py`: `tools/texture_catalog.py` on a 12-line
fixture (one row per name, the first user and the count of the others, the size and level notes,
the European column, `--check` returning 1 on a changed file, repeatable output). It needs Python only
([PACKS.md](PACKS.md#exporting-every-texture-of-the-disc)).

`region_literals_check` runs `tools/check_region_literals.py`: at the port's sites (every C file
under `port/` but the tests, the generated tables and the region tables, and the port's blocks in the
17 game files that carry port hooks) a layout, menu row, story flag, stage or pad bit written as a
number, or the European value of a region table field that differs between the discs, is a finding
unless the line routes it through `ico_region_cur()`, a `PAL_<SET>` selector or an `ICO_<SET>`
predicate, or sits in a disc's own arm (a function named `_ntsc`, `_jun26`, ...). Issue 147 was
this shape (`gflagOn(382)` on the North American disc). `tools/check_region_literals_allow.txt`
lists the sites checked by hand, each with the discs' numbers; a stale entry fails too. `--list`
prints every finding. `region_literals_selftest` (`tools/test/region_literals_test.py`) plants one
finding per category in a temporary tree (`tools/test/region_literals/`) and checks that each is
found once, that routed lines and the game's own lines are not, and the allow list's rules. Both
need Python only.

`docs_check` runs `tools/check_docs.py` over README.md, `docs/*.md` and `docs/port/*.md`: relative
links and their anchors, history and package-code wording, issue numbers and internal words in the
player guides, TODOs, and the package's list of player guides; `tools/check_docs_allow.txt` holds
the allowed exceptions (top-level `CMakeLists.txt`, `docs_check`; `tools/check_docs.py`,
docstring). `python3 -I tools/check_docs.py` runs it without a build.

`test_paths_check` runs `tools/check_test_paths.py`: no test list, test script or test registration
(the lists under `tools/` and `port/**/test/`, every CMake file, the C and Python test sources'
string literals) names an absolute path, a home folder, a path that climbs out of the tree or a
machine-local dump folder; each hit is printed with its file and line. Its allow-list,
`tools/check_test_paths_allow.txt`, names the files not converted to fixtures yet, and a listed file
that names no such path any more fails too (the list only shrinks). `test_paths_selftest` runs its
rules on fixed lines. `rdfix_check` runs `tools/rdfix_check.py --all`: every committed fixture
parses with no art section ([TESTING_FIXTURES.md](TESTING_FIXTURES.md#the-checks)). All three need
Python only, and the first runs in the pre-commit hook and CI's hygiene steps.

`gl_kind_check` runs `tools/check_gl_kind.py`: outside `port/rhi` no comparison with
`RHI_BACKEND_OPENGL` alone (behaviour of the OpenGL library tests `rhi_backend_is_gl`, so OpenGL
ES has it too), no `case RHI_BACKEND_OPENGL:` without OpenGL ES's case beside it, and no OpenGL
ES name in the automatic fallback order ([BACKENDS.md](BACKENDS.md#opengl-es)). The sites that
tell the two apart on purpose are listed with a reason each in `tools/check_gl_kind_allow.txt`;
an entry that matches nothing fails too. `gl_kind_selftest` runs its rules on fixed sources.
Python only, no build.

`android_build_check` runs `tools/check_android_build.py`: the `android-arm64` preset's
`ICO_RHI_*` and `ICO_SHADERS_*` cache variables (with those it inherits) and
`android/app/build.gradle`'s `-D` arguments name the same variables with the same values (a
variable in one alone fails), and `AndroidManifest.xml` keeps the Vulkan version feature
required and, with `ICO_RHI_OPENGL_ES` on, one `android:glEsVersion="0x00030001"` feature not
required (none with it off) ([BACKENDS.md](BACKENDS.md#opengl-es)). `android_build_selftest`
runs its rules on fixed texts. Python only, no build.

`andcc` runs `tools/andcc.py`: every C file of the Android program through the NDK's clang,
syntax only, with the flags the `android-arm64` preset gives it (the port's own `-Werror`; the
game's warnings stay warnings, so a finding is what would stop the APK's build), and again with
`ICO_RC_TOOLS=1` for each file that names the switch or includes a header that does. Its compile
database is made by each run: a configure only of the preset into `andcc/` in the build folder
(no build), so a new file or flag is in it. A configure makes no build-time header: each include
folder of that configure is followed by the same folder of the build running the test (the
shaders, the version header), and a generated source is checked from that build's copy or counted,
by name, as not checked; the vendored libraries are not checked. Without an Android NDK
(`ANDROID_NDK_ROOT`, `ANDROID_NDK_HOME` or `tools/toolchain/android.env` from
`tools/fetch_android.sh`) it prints `andcc: SKIP: no Android NDK` and is skipped (CI's suites).
`python3 -I tools/andcc.py --host <build> --out <folder> <file> ...` checks the files named.
`andcc_selftest` runs it with a fake NDK and a fake `cmake` (the skip, the configure's
arguments, a finding named, the counts). No game.

`jni_stack_check` runs `tools/check_jni_stack.py`: Android's Java calls stay off the game's
fiber stacks ([PLATFORM.md](PLATFORM.md#java-calls-and-the-games-fibers)): `SDL_GetPreferredLocales`
only in `sysconf.c`'s two host answers, each answering from the value primed before the boot,
and `main_host.c` priming it before `ico_host_init`; `ico_android_restart` called only through
the restart's chain down to the host loop (`ask_restart`, `restart_step` or `start_back`, the
window's pump or start, `ico_window_pump`, `host_main`); and `ico_android_restart` checking the
stack and a pending exception before its first Java call. `jni_stack_selftest` runs its rules on
fixed texts (a call from the Settings page, an unprimed locale, a guard after the call). Python
only, no build.

`cmake_policy_check` runs `tools/check_cmake_policy.py`: every script a CMake file or a `tools/`
shell script runs with `cmake -P` opens with `cmake_policy(VERSION 3.10)` (or a later version). A
`-P` script starts with no policy set: CMake 3.31 (the build host's) then reads every policy unset,
CMake 4 (CI's, `tools/toolchain`) reads every policy of CMake 3.5 or earlier as NEW. So
`if(expect STREQUAL "same")` read the quoted word as a variable named `same` on 3.31 and as the word
on CMake 4, and a check covered less on one of them. A `-P` argument the guard cannot follow to a
file of the repository fails too. Python only, no build.

`rc_tools_gate` runs `tools/check_rc_text.py --selftest`: the rc label rule (`-rc[0-9]+$`), the
text search in a plain file and in a zip's inflated entries (UTF-8; UTF-16 for the absent check),
`--label`, `--expect`, `--cmake-flag` and `--gradle-flag`, `strings_en.c`'s row text inside `#if
ICO_RC_TOOLS`, `CMakeLists.txt`'s and `build.gradle`'s defaults and release-label refusals, the
manifest's provider enabled by the placeholder, and each `tools/package_*.sh` taking its switch from
the checker and checking its program with `--label`, never turning the tooling on itself, and the
opening's capture compiled in an rc build on Android alone: every `window_capture_*` call in
`window_host.c` and every code line of `window_capture.c` and `.h` inside `#if ICO_RC_TOOLS`
(not its `#else`; comments blanked, string literals kept), and `window_capture.c` and
`capture_trigger.c` named in `CMakeLists.txt` inside `if(ICO_RC_TOOLS AND ANDROID)` alone (a
test program's `add_executable(<name>_test ...)` apart), with the scanners' own cases; the bench
the same (`window_bench_*` calls, `window_bench.c` and `.h`; `window_bench.c`, `bench_plan.c` and
`rd_bench_run.c` in that `if()`), and the absent check looking for the bench's line marks
`window: bench: ` and `bench: frame ` too.
`rc_tools_binary` runs `tools/check_rc_text.py --expect absent` on this build's `ico_pc` (`present`
in a window build with `ICO_RC_TOOLS` on; Android's `libmain.so` and a cross build too: the program
is read, never run); the absent check also refuses the rc bench's rows that price this release's
units (`BENCH_ROW_MARKS`) and a release candidate's default's words (`RC_WORDS_MARKS`), and
both checks ask the program for the native draw's start line in every build with a renderer
(`NATIVE_ON_MARK`: the native draw is on by default in a release too; a headless `ico_pc` links no
renderer, so CMake passes `--headless` there); `rc_tools_gate` checks the sources hold the
refused marks where a release cannot link them, refuses a bare `#ifdef ICO_RC_TOOLS`, and checks
the units on in a release by the owner's ruling (`RELEASE_ON_UNITS`: the native draw, its shared
vertices and position-only stream, the one-pass present, the softening in the reduction with its
fades entries, the softening's pairs) give their release words outside any `#if ICO_RC_TOOLS`,
with their default macros 1 in every build
([BUILDING.md](../BUILDING.md#release-candidate-tools)).

`game_data_ranges_selftest` runs `tools/check_game_data_ranges.py --selftest` (made-up nm tables:
the ELF and PE bounds, a symbol on either side, a file static twice, no bounds, brackets out of
order). `game_data_ranges_binary` reads this build's `ico_pc` with the toolchain's `nm` (not on
Android or Apple; a cross build too, since nothing runs): ten of the game's globals, the file
statics `texTable` and `cdvdThreadStack` among them, inside the game data ranges and four of the
port's outside ([PLATFORM.md](PLATFORM.md#game-data-ranges)).

`hlsl_fxc_check` runs `tools/check_hlsl_fxc.py` over `port/shaders` (Python only, no build products):
it fails when a word FXC reserves (`pass`, `sample`, `line`, `point`, `linear`, `texture`, ...) is
declared as a variable, parameter or struct member, because the Direct3D 11 backend compiles the
HLSL with FXC at run time and DXC (Vulkan, OpenGL, Direct3D 12) accepts those names. It cannot see
FXC's X4000 "potentially uninitialized variable" error class; that shows in a Windows log.

`spirv_check` runs `tools/check_spirv.py --sizes` over the SPIR-V modules the build compiled
(`<build>/shaders/*.spv`): a vertex shader has no vector of booleans, no `any()`/`all()` and no
boolean select, and uses only the opcodes of the envelope's set (a loop, `dot()`, a
logical-not-equal or an undefined value named), every module stays within its stage's size budget
in words (the sheet text entries `font_sheet_*` within their own, a tenth above their largest:
[SHADERS.md](SHADERS.md#branches-from--and-)), no module carries an array as a value (a whole-array load, store, construct, insert,
phi, select or copy), no vertex shader keeps a local array
([SHADERS.md](SHADERS.md#the-envelope)) and every module's header is SPIR-V 1.0 (the Vulkan 1.0
target, [SHADERS.md](SHADERS.md)); the log lists each module's words, instructions, blocks,
phis, loops, dot products, vector comparisons, boolean selects and `any()`. The vertex pre-pass's
entries (`vu_*_pre_vs`) need no plain variant and take the plain budget. Its `intlane` gate fails
a `vu_*` module with an `OpBitcast` of a float that a buffer load produced (an integer lane read
through a float load: a bone address, mark byte, card bit, table index or VuCB `uint4` vector whose
bits are a denormal float a driver may flush; issues 163/164,
[SHADERS.md](SHADERS.md#integer-lanes-never-through-a-float-load)): the shaders with those lanes
read through `float4` loads give 84 findings, the current ones none. `python3 -I tools/check_spirv.py --sizes <build>/shaders` runs it by
hand; on single files (`check_spirv.py a.spv b.spv`) it skips the variants gate.

### The save states' carry-over guard

`tools/state_carry_check.py check` judges a shipped program and its symbol file with the tree's own
save code ([PLATFORM.md](PLATFORM.md#the-carry-over-guard): what it checks, the classes, the exit
statuses, where the packages and CI run it). By hand, on a staged Android library:

```
python3 -I tools/state_carry_check.py check --binary dist/stage/android/libmain.so \
    --syms dist/stage/android/libmain.syms.gz --workdir build-host/tmp/carry \
    [--probe build-host/linux-x64/port/platform/state_carry_probe | --cc gcc]
```

The last line of its report is the verdict (`CARRIES`, `PINNED`, `NEVER` or `UNJUDGED`); above it
each class's count and its unnamed targets. A `PINNED` verdict lists every unnamed initialised
pointer: name it in the save's rules (`state_xbuild.c`), or move the pointer out of the game's
data. Its tests: `state_carry_check` (the self-test over `state_carry_fixture.c` in every layout
the host's compilers make), `state_carry_image` (the loader mirror against
`ico_state_image_range`) and `state_carry_xbuild` (two real links of one program carrying a state
both ways); [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md#portplatformtest) says what each holds.

`tools/state_carry_check.py legacy` judges every release's states the tables cover against a
library with the load's own code, a count line per release (the package runs it on the signed APK after `apkcheck`;
[port/state_legacy/README.md](../../port/state_legacy/README.md) says what it judges). By hand:

```
python3 -I tools/state_carry_check.py legacy --binary dist/stage/android/libmain.so \
    --syms dist/stage/android/libmain.syms.gz --workdir build-host/tmp/legacy \
    [--apk dist/ico-pc-<label>-android.apk] [--probe <build>/port/platform/state_carry_probe | --cc gcc]
```

Without `--apk` it reads the repository's `port/state_legacy`; `--name <table>` judges that table
alone. It exits 1 on a release table the load cannot read, a refusal of the last release's states
neither `not_held.txt` proves nor `code_changes.txt` records, or an earlier release's refused start
its game data holds (every one of its states) that `code_changes.txt` does not record; an earlier
release's other refusals are listed. `state_name`'s `test_legacy_judge` covers the same code
(`port/platform/state_legacy_judge.c`) on a synthetic table, an earlier release's namesakes file
included.

`android_syms_layout_rows` (`tools/test/android_syms_layout_rows_test.py`, no build) covers the
Windows layout gate's cause line and the start pad
([PLATFORM.md](PLATFORM.md#game-data-ranges)). It reads `port/state_legacy/layout-windows-x64.txt`
(the start, the largest alignment and the game's sections in ascending order) and checks that
`game_data_range.c`'s pad has that alignment and puts the `a` bracket at the recorded start's
residue wherever the port's `.data` before it ends. A GNU ld map made from the rows must read back
as the rows (`layout-rows`). Against another hash, `layout ... MAP` must print `the same objects
at other offsets: the range's start alignment` with the first moved object and the residue when
the sections from a 64-aligned one on stand 0x20 earlier. It must name the object when one size
differs, and say that an item inside an object changed when the offsets are the same. The
recorded hash must pass with no cause line.

## Which tests a change needs

- A new Options row: `ctest -L ui`. `settings` builds every page and compares its rows with fixed
  lists (`port/ui/test/settings_test.c`, `testBuild`), so a new row updates those lists; new
  settings cases go in `port/ui/test/settings_extra_test.c` (its header). `settings_render` draws
  every screen, `menu_text` the rows in the sheets' look, and `font_audit` (every code point inside the
  font subsets, `tools/font_audit.py`) and `font_coverage` (a glyph for each) check the row's text
  in the eight languages; `strings_complete` fails until every table has the new strings, and
  `strings_sync` until every community table has the new row's line in its end block with the
  current English quoted (`tools/strings_sync.py --write` / `--refresh-comments`;
  `strings_sync_selftest` checks the tool's parse on fixed inputs). A new
  game button, action or controller source (`target_names`, `gp_names`) needs a button picture
  (`port/ui/pad_glyphs.cmake`) or a row with its reason in `tools/check_button_pictures_allow.txt`,
  or `button_pictures` fails (`tools/check_button_pictures.py --check`; a row left behind for
  something that has a picture fails too; `button_pictures_selftest` checks the rules on fixed
  inputs). A new
  Japanese character needs `tools/subset_font_ja.py` run again (`font_subset_ja` fails until it
  is), a new Hangul syllable `tools/subset_font_ko.py` (`font_subset_ko`), a new character of the Chinese
  table `tools/subset_font_zh.py` (`font_subset_zh`), a community translation's character outside
Arimo's ranges `tools/subset_font_arimo.py` (`font_subset_arimo`). A gameplay option also needs `options`
  (`port/game/test/options_test.c`).
- A new config key: `config` (the reader, writer and precedence, `port/config/test/config_test.c`),
  `host_config` when `ico-pc.ini` maps it (`port/platform/host_config.c`, `ini_map`), `settings`
  when a row writes it, and the module's own test (`options`, `photo`, `appearance`, `input`).
- A new texture-pack format: `texpack_load` (each loader on files built in memory,
  `port/render/test/texpack_load_test.c`), `texpack`, `texpack_e2e`, and with `ICO_TEXPACK_DIR`
  `texpack_pack_files`; `package_textures` when the shipped README changes
  ([PACKS.md](PACKS.md#tests)).
- The render thread: `frame_mailbox`, `pace_loop`, `lifecycle`, `host_config` and `rhi_vk` (the
  thread submit and thread record cells; `rhi_d3d12` on Windows), `rd_submit_queue` (the submit
  thread's queue), `rd_thread_ab`, `rd_tex` (its `threadSlotAhead`: the slot ahead held as a fence
  that does not pass, the game side's texture calls do not wait, the next picture takes that slot,
  as the device has it, with `ICO_RD_SUBMIT_THREAD=0` and with `ICO_RD_SLOT_AHEAD=0`; its
  `threadFair`: a call waiting for one picture's reads runs before the next picture's begin, the
  wait counted in the walk; its `threadRoomAhead`: the display's wait for room in the present
  queue made at the end of the picture before, held there without a read wait, taken by the next
  acquire, with `ICO_RD_ACQUIRE_AHEAD=0` never made; its `threadOriginal`: Frame rate Original's
  frames handed over by `rd_end_frame`, the gate on the game thread, the pixels byte for byte the
  thread-off run's, with `ICO_RD_ORIGINAL_ASYNC=0` inside the step; and `rd_tex_test` under
  the tsan build), `rd_present` (the deferred state picture, the slot waits by whose), `rd_replay_tool_save_blended` (the
  interpolation on the render thread); the device runs are the window's, with `[dev]
  render_thread = sync` against `off` for the same pictures ([PLATFORM.md](PLATFORM.md#the-render-thread)).
- A pacing change: `pace_policy`, `pace_loop` and `perf_block`
  (`ctest -L platform -R '^(pace_|perf_block)'`), and `rhi_vk_present_mode` for the present-mode choice. The Windows
  vblank clock (`port/platform/display_clock_win.c`) and the D3D12 waitable swap chain have no
  ctest and are checked in a Windows build, on the `lock held` and `window: display:` lines
  ([DISPLAY.md](DISPLAY.md)).
- A new shader: `shaders_table`, whose `expected[]` lists every embedded entry
  (`port/shaders/test/shaders_table_test.c`), then `ctest -L rhi` and `-L render`
  (`shaders_pixel` and its variants, `vu1` for a VU shader, `gs_math`, `rhi_d3d12_plan`); on
  Windows `rhi_d3d12` and `compare_backends.cmd` for the DXIL side. Any shader change:
  `spirv_check` (the vertex shaders' shape and envelope, the size budget, no array-typed values,
  no local array in a vertex shader, the SPIR-V 1.0 header) and `hlsl_fxc_check` (`python3 tools/check_hlsl_fxc.py`: no word
  FXC reserves used as an identifier; FXC's "potentially uninitialized variable" errors it cannot
  see). A change to a VU vertex shader or to the card test
  ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-card-test)): `vu1`, `vu1_mali`, `rd_native` and the frame
  gates ([Render gates](#render-gates)), whose pictures must not change.
- A new achievement: `achievements`, which fails unless one of its runs unlocks every achievement
  and each has a title and a description in every language; its count check
  (`ico_ach_count() >= 20 && ico_ach_count() <= 30`) bounds the table, which holds 30
  (`port/game/test/achievements_test.c`; `port/game/achievements.c`, `s_defs`). `font_coverage`
  checks the new strings' glyphs.
- A change to `tools/region_blocks.py`: `python3 -I tools/region_blocks.py --selftest`; a change
  in what it emits updates `tools/test/region_blocks/expected.c`, `expected_report.tsv` or
  `expected_bits.txt` after reading the difference, and a new class or pattern gets a block in
  `fixture.c`.
- A change to the renderer that either backend runs: `ctest -j1 -L gl` ([The render suite on
  OpenGL](#the-render-suite-on-opengl)) besides `-L render`, and `native_frame_check.py compare`
  when the pictures of a dump may differ between the backends.
- A port site that names a layout, menu row, story flag, stage or pad bit: `region_literals_check`
  (the number goes through `port/core/region.h`, or into the allow list with each disc's number).
- The start-up screen (`port/platform/start_screen.c`, its drawers, the letters, the music, the
  first-start lines): `start_screen`, `start_screen_present`, `start_symbol_draw`, `start_letters`
  (and `start_letters_disc_<disc>` with the images), `start_lettering`, `early_disc`, `start_music`
  and, in a window build, `start_music_host` (also for the change session in
  `port/platform/window_switch.c`); `rd_start_frame` when
  the frame the renderer is made at changes ([PLATFORM.md](PLATFORM.md#the-start-up-screen),
  [AUDIO.md](AUDIO.md#the-start-up-screens-music)).
- A change to these documents: `docs_check`.
- A change to a test list, a test script or a test's registration: `test_paths_check` (no path outside
  the repository) and `cmake_policy_check` (a new `-P` script's first line); to a fixture, its manifest or its tools: `rd_fixture_format`, `rd_fixtures_check`,
  `rdfix_check`, and the tests that list it ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)).

## CI

| workflow | job | runner | what it runs |
| --- | --- | --- | --- |
| `ci.yml` | `linux` | `ubuntu-24.04` | the hygiene checks (no disc data, format, no `ICO_HOST` conditional, no region block, stack-layout, struct-cast and call-type audits, the shard split's self-test, generated files fresh), then the `win-x64` cross build (tests built; the renderer's Direct3D 11 set uploaded for `windows`) |
| `ci.yml` | `tests` | `ubuntu-24.04` | twenty runners: the `linux-x64` headless suite in 6 shards, `linux-x64` window in 2, `linux-x64-clang` in 2, `asan` in 8, `fptrap` in 2; each builds its preset's `all tests`, checks the suite's cost table and runs one shard of its `ctest`; the tests that replay the committed fixtures run in `linux-x64` and `asan` only ([below](#the-ci-shards)) |
| `ci.yml` | `bench` | `ubuntu-24.04` | the rc bench's own tests (ctest label `bench`, [below](#the-benchs-tests)) on the `linux-x64` build; its test step continues on error, so it reports and never fails the run |
| `ci.yml` | `windows` | `windows-2022` | after `linux`: the renderer's tests from the `win-x64` build on Direct3D 11 through WARP, the debug layer tried ([above](#the-render-suite-on-direct3d-11-warp)) |
| `ci.yml` | `extra` | `ubuntu-24.04` | the `win-x64-clang` cross build |
| `ci.yml` | `linux-arm64` | `ubuntu-24.04-arm` | the no-disc-data check, the `linux-arm64` preset with `ctest` (without the filtered-pixel render tests and the tests that replay the committed fixtures), dispatched for a release, the arm64 package instead of the tests (kept as an artifact and attached to the release's draft) |
| `ci.yml` | `linux-arm64-filtered` | `ubuntu-24.04-arm` | the filtered-pixel render tests the `linux-arm64` job leaves out, in 2 shards, not gating (never run for a dispatched package) |
| `ci.yml` | `linux-arm64-fixtures` | `ubuntu-24.04-arm` | the tests that replay the committed fixtures, which the `linux-arm64` job leaves out, in 4 gating shards, without the filtered-pixel names (never run for a dispatched package) |
| `ci.yml` | `android` | `ubuntu-24.04` | the debug APK (`assembleDebug`), `tools/check_android_flags.sh`, the APK structure checks |
| `ci.yml` | `apple` (`macos`, `ios`) | `macos-15` | the macOS app and the unsigned iPhone IPA built and packaged (`apple-build.yml`), nothing kept; no test runs on the Mac |
| `ios.yml` | `build-ios`, `build-ios-2`, `publish-ios` | `macos-15`, `ubuntu-24.04` | dispatched for a release: the unsigned iPhone IPA from the tag (`apple-build.yml`; the second build only when the first did not succeed), attached to the release's draft |
| `ios.yml` | `build-macos`, `build-macos-2`, `publish-macos` | `macos-15`, `ubuntu-24.04` | dispatched for a release: the macOS app from the tag (`apple-build.yml`; the second build likewise), attached to the release's draft |
| `ios.yml` | `assets` | `ubuntu-24.04` | the release's draft holds the three Apple files (`tools/release_assets.py check --group apple`); red here is a draft without them, which is not published |
| `ios.yml`, dispatched with `check_only` | `build-ios`, `build-macos` | `macos-15` | the dispatched branch's IPA and macOS app as the run's artifacts, no release, nothing attached |
| `repeat-tests.yml` | `repeat` | `ubuntu-24.04`, `ubuntu-24.04-arm` | on a push to a branch `repeat/<name>` or dispatched: a named set of tests (a regex) run many times in a row, one at a time, in `linux-x64`, the `linux-x64` window build and `linux-arm64`, each configuration's runs spread over jobs side by side, plain and beside four busy loops; only those tests' programs are built ([Time in tests](#time-in-tests)) |

(`.github/workflows/ci.yml`, jobs `linux`, `tests`, `windows`, `extra`, `linux-arm64`, `linux-arm64-filtered`, `linux-arm64-fixtures`, `android`, `apple`;
`.github/workflows/ios.yml`; `.github/workflows/apple-build.yml`, the Apple build both call.)

The triggers, steps and caches are [../BUILDING.md](../BUILDING.md#continuous-integration)'s.

### The CI shards

A `tests` runner lists its build's tests with `ctest --show-only=json-v1`, checks them against its
suite's cost table (`tools/ci_shard.py check`, the guard below), and
`tools/ci_shard.py split --shards N --index K --parallel 4` writes shard K's names for
`ctest --tests-from-file`. The split is a pure function of the test list, the cost table, N and the
parallel level, so the N runners of a suite agree without talking: tests that share a fixture
(`FIXTURES_SETUP`, `FIXTURES_REQUIRED`: `rd_pixel` with the `rd_replay_tool*` and `rd_vu*_ab_pixel`
tests that read its dump, `state_recover_files` with its readers, `texpack_disc` with its) form one
group, so ctest never runs a setup twice; groups go heaviest first to the shard whose estimated
time grows least, a shard's time at `--parallel 4` being the larger of a quarter of its seconds
and its longest test (a 50-minute test gets a shard of its own plus small tests in the other three
slots, rather than a shard of average seconds that then waits on it); a test the table does not
name counts at the table's median. `--cost-data` also writes the shard's tests and seconds as the
build's `Testing/Temporary/CTestCostData.txt`, which ctest reads to start the costliest tests first
under `--parallel` (CMake's `COST` test property: "tests in the test set will be run in descending
order of cost"), so a long test does not start last and finish alone. Each runner prints every
shard's test count, seconds, longest test and estimated minutes, and the tests the table lacked
(`tools/ci_shard.py`, header). `--selftest` (the `linux` job) checks that every test lands in
exactly one shard, a fixture's tests together, the same split twice, the parallel estimate, the
selection switches and the guard, and that each committed table parses.

Selection: `--include RE` and `--exclude RE` (repeatable; an empty one excludes nothing) split
only the matching or the other tests, and `--fixture-tests run|skip|only` keeps, leaves out or
splits alone the tests that replay the committed fixtures (a `-DFIXTURES=` argument in the test's
command, [TESTING_FIXTURES.md](TESTING_FIXTURES.md)). What each suite runs is one field a
`tests` matrix line, `fixture_tests`, plus two workflow variables:

| suite | the fixture tests | why |
| --- | --- | --- |
| `linux-x64` | run | the reference: every test once |
| `asan` | run | AddressSanitizer and UBSan find a different class of defect (memory errors, undefined behaviour) on the paths only the fixture replays reach: glow chains, DATE cuts, shadow tiles, the VU record paths |
| `linux-x64-window` | skip | a fixture test compares two render paths on lavapipe; the answer is the same under gcc, clang and the window build, so a second compiler or the window link adds no coverage of it |
| `linux-x64-clang` | skip | the same |
| `fptrap` | skip | the same; the float traps stay on every other test |
| `linux-arm64` | skip | its gating tests, or a release's dispatched package, stay about 25 minutes |
| `linux-arm64-fixtures` | only, in 4 gating shards | arm64's own float and lavapipe build on the fixture replays |
| `linux-arm64-filtered` | the filtered-pixel names alone (`rd_present_scene_ab` is one), not gating | lavapipe on arm64 misses their comparisons by an LSB or two |

Every other test runs in every suite. A skipping suite keeps every non-fixture test, the
synthetic render tests among them; what it loses is that compiler's or that build's run of the
fixture replays. To change a suite, flip its `fixture_tests` on each of its matrix lines and rerun
`plan` for its shard count.

`ICO_CI_EXCLUDE` (a regular expression in `ci.yml`'s `env`, passed as `--exclude` to every
`tests` shard and the three `linux-arm64` jobs) names the tests left out of CI in every suite; they
stay registered and run locally, and the guard still wants their lines. Today it names
`rd_lamps_lowres_ab`: two of its rules are stale against the game's own frames (they fail with
the renderer as it was before the fixtures too: "fillhold holds one crack fill more", which cannot hold where the late pass is
the join alone, and lowresms's WORK3 bound of 48 levels, which the opening's sun frame exceeds at
61), and it is the longest test (an assumed 1200 s locally, about 34 minutes in `linux-x64` and 56
under `asan`). The repair of those rules removes it from `ICO_CI_EXCLUDE`.
`ICO_ARM64_FILTERED` is the filtered-pixel names the two gating `linux-arm64` jobs leave out.

Three tests are local-only by design and need no exclusion: `native_frame_gate_b`,
`coverage_corpus` and `rd_boot_present` (label `local`) exit 77 with a `SKIP: local-only
validation: ...` line naming the input they lack (`ICO_SWEEPS`, `ICO_COVERAGE_CORPUS`,
`ICO_BOOT_DUMP_DIR`), which ctest reports as skipped (`SKIP_RETURN_CODE 77`), not failed.

The cost tables `tools/ci_costs/<suite>.txt` (one each for `linux-x64`, `linux-x64-window`,
`linux-x64-clang`, `asan`, `fptrap` and `linux-arm64`) are `<name> <seconds>` per test, from that
suite's own job logs of a green CI run (the run is named in the table's second line,
`--parallel 4`). One table for all suites misbalanced them: the same test costs about 1.4 to 1.7
times as much under asan as in the plain build (CI run 43558388684, the render tests), and the
first sharded run's shards of a plain suite ran 21 to 36 minutes apart. A line ending in
`# estimate: ...` is not a CI measurement: it is a test's newest passing time in the merge checks'
logs (`build-host/tmp/release/logs/merge-*.{first,rest,lvp}.log`) times the suite's host-to-CI
ratio, written by `tools/ci_costs_update.py` for a test CI has not timed yet (a new test, or a
test that replays the committed fixtures and skipped in CI while it read a machine-local dump).
The ratio is measured on the tests the table and the logs both time (at least 5 s in each): the
sum of their CI seconds over the sum of their local seconds, one for the render tests and one for
the rest. On the build host (4 cores, lavapipe, `-j1`, while other work runs) against CI run
43558388684 and the merge checks up to 2026-11-16 it is 1.69 for `linux-x64` (118 tests, the
per-test quartiles 1.25 to 2.10), 2.00 for the window build, 2.00 for clang, 2.82 for asan, 1.79
for fptrap and 1.54 for `linux-arm64`.

The guard: `tools/ci_shard.py check` fails a `tests` runner (and the `linux-arm64` job) when a test
of the build has no line in the suite's table, or a test that replays the committed fixtures has
less than 1 s in it (the `0.00` a test keeps from a CI run where it skipped). Such a test would otherwise be
split by a guess, and one slow guess unbalances a suite. A package that adds or converts a test
adds its lines:

```
python3 -I tools/ci_costs_update.py update --build-dir build-host/int-linux-x64 --write
```

which reads the build's `CTestTestfile.cmake` files (nothing is run), keeps every measured line,
estimates the missing ones from the merge checks' logs (`--local-log` names other logs,
`--assume NAME=SECONDS` gives a local time no log has, such as a by-hand measurement), prints each
suite's ratio and the tests it could not time (a fixture test with no time gets the median of the
other fixture estimates, any other test the table's median), and rewrites the tables.
`tools/ci_costs_update.py plan --build-dir ...` then prints each suite's total, its shards'
estimated minutes for the workflow's counts, and the fewest shards that keep a shard under a
target (`--target-min`, default 25) or reach the suite's longest test, over the tests the workflow
gives the suite: it reads each suite's `fixture_tests`, the `linux-arm64-fixtures` shards and
`ICO_CI_EXCLUDE` from `ci.yml` (`--fixture-tests` and `--exclude` override them).

After the first green CI run that times the new tests, measure the tables from it:

```
python3 -I tools/ci_costs_update.py fetch-ci <run id> build-host/tmp/ci-logs/<run id>
python3 -I tools/ci_costs_update.py update --build-dir build-host/int-linux-x64 \
    --ci-logs build-host/tmp/ci-logs/<run id> --write
```

(`fetch-ci` saves the `tests`, `linux-arm64`, `linux-arm64-filtered` and `linux-arm64-fixtures` job
logs with read-only `gh` queries; `update --ci-logs` takes every line from them, the largest time
of a test that appears twice, and estimates only what that run did not time.) Refresh the tables
this way when a suite's shape changes: a new slow test, or a shard far over its siblings in the
printed minutes. The build tree's own `Testing/Temporary/CTestCostData.txt` is not a source: its
averages cover every run since the tree was made, most of them before a test's present cost (on
the development machine on 2026-11-03 it gave `settings_render` 0.26 s over 215 runs where the
last run took 57 s).

Expected wall time. A shard's tests take about a quarter of the summed seconds of its tests (CI run
43558388684: 23.0 minutes of step for 22.5 of estimate, 27.9 for 26.8), at least its longest test,
and a shard's fixed part is about 2.5 minutes (job setup and host packages about 40 s, the venv,
the cache restores, the build from ccache 60 to 120 seconds). GitHub runs at most 20 jobs of the
account at once on the Free plan ("Job concurrency limits for GitHub-hosted runners",
docs.github.com/en/actions/reference/limits; macOS at most 5 of them), and a push's run has 34
jobs, so the run's wall time is set by its total job-minutes over 20 runners as much as by its
longest job; more shards add 2.5 fixed minutes each and help only while the run stays under 20
jobs.

The tables now come from CI run 46977865974 (2026-12-02), which every `linux-x64`, `asan` and
`linux-arm64-fixtures` shard ran into its job limit (120 and 90 minutes) without failing a test
for time but `rd_pass_cut_ab`. Its tests that run `rd_replay_tool` took two to four times their
earlier CI seconds (`rd_glow_light_ab` 1098 s under `asan` in run 45671414301 of 2026-11-25,
5904 s here; `rd_replay_tool`, one replay of `rd_pixel`'s small frame, under 1 s then and 8 to 13
s here), the other tests about the same (`rd_pixel`, `rd_present*`, the unit tests), and
`rd_replay_tool --list`, which makes no device, 0.01 s in both. A context of the tool with a
device runs the crack fill's swap check, and with it the lamps' list, whose checks grew from two
(the blur's fold and the glow's paste) to some twenty-five in the fixed order of
`port/render/rd_start_checks.h` (`BLUR_FOLD4` to `GLOW_STRAIGHT`, then the softening's rows, the
aura's rows, the menu's and the post effects' lean entries), each drawing and reading back cases at
SCENE's size; a `--pass-dump` run with `--present` makes two contexts. So the tables hold the run's
measured line for every test it finished, and for a test it did not reach that runs the tool the
earlier line times the growth the run measured on the suite's finished tool tests (`linux-x64`
3.32 for the lines CI measured before and 2.67 for the estimated ones, `asan` 3.13 and 2.39,
`linux-arm64` 2.61 and 1.69), or the test's time in one of the run's finished x64 suites times 1.3
(`linux-x64`) or 2.0 (`asan`) where that is more; `rd_pass_cut_ab`'s line is its 3600 s over the
share of its 124 tool runs done at the cut (117 in `linux-x64`, 115 on arm64, 63 under `asan`).
Every such line says so (`# estimate: ...`). A green run's `update --ci-logs` replaces them.

Estimated test totals a suite, in minutes of `--parallel 4` time over the tests the workflow
gives it (`plan`, `ICO_CI_EXCLUDE` left out): `linux-x64` 826, window 106, clang 85, `asan` 1067,
`fptrap` 90 (the last three without the fixture tests), `linux-arm64`'s fixture tests 577; the
longest test is `rd_pass_cut_ab`, about 118 minutes under `asan` (estimated), and
`rd_release_mali_gate` took 81 in `linux-x64`. The shards (the job adds its fixed part, about 8
minutes in run 46977865974: `asan` 2/6's test step began 7.6 minutes into the job):

| suite | shards | tests a shard (estimate) | job (model) |
| --- | --- | --- | --- |
| `linux-x64` | 6 | 137.7 min | about 150 min |
| `linux-x64-window` | 2 | 52.9 min | about 63 min (44 and 73 in run 46977865974, the old split) |
| `linux-x64-clang` | 2 | 42.4 min | about 52 min (42 and 52) |
| `asan` | 8 | 133.3 min | about 145 min |
| `fptrap` | 2 | 44.9 min | about 55 min (48 and 54) |
| `linux-arm64` (build, gating tests without the fixture tests) | 1 | | about 40 min (measured), a release's dispatch packages instead of testing |
| `linux-arm64-filtered` | 2 | | about 26 min (measured) |
| `linux-arm64-fixtures` | 4 | 144.2 min | about 155 min |
| `linux` | | | about 8 (measured) |
| `windows` (after `linux`) | | | about 23 (measured) |

The run is 33 jobs and about 3160 job-minutes, so 20 runners need at least 158 minutes; a
simulation of the queue gives 185 minutes when the long jobs start first and 237 in the workflow's
order: about three to four hours. A `tests` job's and a `linux-arm64-fixtures` job's timeout is
360 minutes, GitHub's limit for a hosted job and about 2.4 times a shard's estimate with its build:
most of the estimate is scaled from a cut run, and main's CI is green before a tag, so a run that
ends is worth more than a short one. A shard much longer than its siblings means its table is
stale.

### Time in tests

A test's outcome must not depend on how a machine schedules its threads (the owner: "we shouldnt
have flaky tests"). Three forms keep the clock out of it:

- **The test's own clock.** Where the code under test takes its time and its waits through a
  seam, the test gives it a clock that stands still until the test moves it, and moves it only
  between two whole looks of the code's thread, so "after N ms" is asserted exactly and "does not
  wait" on the state, not on a stopwatch (`start_music_host_test.c`: `StartMusicWiring.ticks_ns`
  and `wait`).
- **A simulated clock under real threads.** A rate requirement (pictures a second of a faked GPU
  through the real render, submit and waiter threads) runs as a discrete-event simulation
  (`rd_tex_test.c`, "the simulated clock"): every time the fake, the tick and the submit thread
  read is the test's (`RdSubmitTestGpu.nowMs`, `callMs`, `waitMs`), every wait of the fake is a
  wait for a simulated time, and the clock moves only when every thread is at rest, to the
  earliest time waited for, waking that one thread. "At rest" is known from the thread layer's
  test hooks (`ico_thread.h` `ico_thread_test_hooks`: threads made and ended, condition waits
  begun and ended, broadcasts). The work between two events takes no simulated time, so the
  rates are counted in simulated seconds and two runs print the same lines, loaded or not. A
  rule's exact counts are asserted where its inputs are scripted (`pfScripts`), at the rule's own
  thresholds by name (`RD_GPU_FIRST_NEED`), not at a copied number.
- **The thread's CPU time.** A CPU budget is read from the calling thread's own CPU time
  (`rd_perf_test.c` `cpuNowMs`), which has neither its waits nor the time a loaded machine keeps
  it off a core.
- **One set of stamps.** Two lengths that should agree are compared on the stamps they were both
  read from, whose arithmetic is exact, not as two measured lengths with a tolerance
  (`rd_perf_test.c`: `rd__perf_passes_stamps`).

A real thread or real work that must be waited for is waited for on its condition. The only
clock bound allowed is a hang's: one that work measured in microseconds or milliseconds cannot
reach on a machine that runs at all (120 s for a thread's next step in `start_music_host_test.c`
and `rd_tex_test.c`; 600 s with not one pipeline compile ended in `rd_perf_test.c`'s background
set, which has no limit on the whole set's time), and the check's text says a hang, not a time.
Whether a test holds on the runners is asked of the runners themselves, without a whole CI run:
`.github/workflows/repeat-tests.yml` runs the tests a regex names 20 times in a row
(`ctest --repeat until-fail`) on CI's own images and configurations, and again beside four busy
loops, when a branch named `repeat/<name>` is pushed (the tests and the count from the lines
`tests=` and `count=` of a `repeat-tests.txt` at its root, else the workflow's defaults) or when
it is dispatched with them ([../BUILDING.md](../BUILDING.md#continuous-integration)).
What these three tests still read from the machine's clock is hang bounds only:
`rd_tex_test.c`'s watchdog of the simulation (120 s with nothing moving) and `PF_HANG_MS`,
`start_music_host_test.c`'s `HANG_S`, `rd_perf_test.c`'s `BG_STALL_S`; `rd_tex_test.c`'s
fairness case also holds a walk for 300 ms of real time, with either order of the two threads
accepted. `rd_perf_test.c`'s budget is in CPU time, so it still depends on how fast the
machine's cores are (20 ms against about 6 measured; 60 under CI), not on what runs beside it.

### Test timeouts

A test's `TIMEOUT` is about twice its slowest configuration's time, measured in CI or estimated as
above, so a slow runner or a stale estimate does not fail a test that is only slow: run
46977865974 cut `rd_pass_cut_ab` at 3600 s in three suites while it was still printing a line for
every tool run (117 of its 124 in `linux-x64`), and it now has 14400. The tests whose line was
above half their `TIMEOUT` were raised the same way: `rd_glow_cheap_ab` 7200, `rd_fades_fold_ab`,
`rd_constant_reads_ab` and `rd_pass_area_ab` 5400, `rd_vu_pm_*` 7200, `rd_cmd_skip_ab` 7200,
`rd_release_mali_gate`, `rd_shadow_skip_*`, `rd_nodual_bench_ab_*`, `rd_bench_hist_ab` and
`rd_post_cost_ab` 10800 (the last two from their local times, 1630 and 1383 s, times asan's 2.82), `rd_glow_light_ab` and
`rd_shadow_fine_ab` 14400, and on `rd_pixel`'s dump `rd_vumerge_ab_pixel` and the `_pixel_uber`
pair 1800, `rd_replay_tool_jitter` 1200, `rd_vustage_ab_pixel`, `rd_vufuse_ab_pixel`,
`rd_replay_tool_loss_bisect` and `rd_replay_tool_snap_swap` 900, `rd_replay_tool_velocity` 600.

### The fixture A/B tests' short forms

A merge check must be short (the owner): every lavapipe test under two minutes on the build host.
An `rd_replay_tool` run of a phone frame cost about 30 s, 25 of them the start-up checks the crack
fill's swap runs inside it (the lamps' and every unit after them in the table), whatever unit the
test was about. The fixture A/B tests of one unit now set `ICO_RD_CHECKS_ONLY` (the table above)
in both runs to the unit's own check and the outer ones it runs inside (`lamps,menu lean`, or
`none` where the unit's check is the tool's own, asked by its switch), so each run costs 5 to 10 s;
the other units are off in both runs alike, so a pair still differs by its unit alone, and the
units' own A/B tests hold them. A unit that turns another unit's entries names those checks too
(`rd_glow_straight_ab`: the paste, the mask and the constant fold; `rd_sprite_straight_ab`: the
reduction above 1x, soft, flat, the softening fold and the reduction in float). Each script also
replays fewer frames and settings, keeping one setting a distinct path; its header names what it
runs and what is described but not run:

| test | runs | described, not run |
|---|---|---|
| `rd_reduce_hw_ab` | phone on the list's first two, desk2x and nodual on the first | the list's other five frames (`rd_sstr_own_run_ab` replays three) |
| `rd_present_scene_ab` | the first fixture at phone and enh2x, the main gate at phone; the kept readers from their on run | desk (16:9 window), the display layer reader (kept for "an upscaler" as FSR 1.0 is), three frames |
| `rd_comp_spec_ab` | the first fixture at phone, mali, msaa, p4xl, p4xlnd; the join's frame at phone and p4xl | desk, four frames |
| `rd_date_one_ab`, `rd_empty_skip_ab`, `rd_no_volume_break_ab` | a volume and a novolume frame; `--keys` on the first | dateone's adreno (the snapshot at an integer scale above 1x), four frames |
| `rd_date_cut_ab` | two frames at mali and phone, `--keys` on the first | adreno (Custom 3x), three frames with the narrow frame's skip |
| `rd_fog_early_ab` | the first fixture at p4xl, desk2x, nodual | orig (1x under the same fakes), four frames |
| `rd_pass_area_ab` | the first fixture and fx-pass-area at both settings | ten frames, each kept whole |
| `rd_fill11_ab` | the first fixture at phone and mali, the third at desk (and gl) | three frames |
| `rd_glow_straight_ab` | the opening's sun at every setting | three frames |
| `rd_sprite_straight_ab`, `rd_sprite_straight_ab_nd` | the lightning at p4xl and p4xlnd; at p4xlfold and nodual, and fx-vu-3086 at desk2x (`_nd`) | three frames |
| `rd_sstr_own_run_ab` | the list's first three | four frames |
| `rd_tail_depth_ab`, `rd_shadow_rects_ab` | the first two frames (the tail depth's settings but p4xl on the first) | two and three frames |
| `rd_hold_ab`, `rd_hold_ab_late` | 6 ticks (8 before); the targets (without `--present`) and the clear at the tablet's setting, the refused frame at the tablet's targets; the targets alone at late and desk (`_late`) | the picture mode (the clear mode's picture is the last tick's presented one; the pass dump's PRESENT was a fresh context's own replay, never a held picture), five pairs of the refused frame |
| `rd_gles_hold_ab`, `rd_gl_hold_ab` | the same script on OpenGL ES (the targets and the clear) and desktop OpenGL (the targets) | as `rd_hold_ab` |
| `rd_lamps_ab`, `rd_lamps_ab_desk` | the title's lamps and dark frames at phone with the two sequences; at phonep, desk and mali (`_desk`) | three frames |
| `rd_lamps_fillpaste_ab` | three frames, the poison arm on the first | five frames |
| `rd_crack_work_ab`, `rd_crack_work_ab_desk` | every frame at phone (the reach of 3 is one frame's); desk21 and desk3x on the first (`_desk`: its pairs byte for byte and its declared crack pixels, the swap or early leave at work) | the desktop settings on four frames |
| `rd_fog_straight_ab`, `_ab_nd`, `_ab_mali`, `rd_fog_straight_sabotage` | the lightning at p4xl and desk3x, nodual and ndlocal (`_nd`), mali (`_mali`); the sabotage p4xl and nodual; the lamps', one-pass and fog straight start-up checks alone | three frames (every committed fog is one state: `-DALL=1` replays them) |
| `rd_fog_ztest_ab`, `rd_fog_ztest_sabotage`, `rd_fog_ztest_default` | the lightning at p4xl and nodual; the sabotage and the default p4xl; the lamps', fog early, fog straight and fog ztest start-up checks alone | the other fog fixtures (every committed fog is one state) |
| `rd_release_on_default` | the lightning at a 640x448 window: the start-up checks the five units' frames draw through (`ICO_RD_CHECKS_ONLY`) with no word of the five units (the VU passes' early twins, the shadows over the volumes' rectangles, the DATE snapshot's pass over its area, the depth copied without its stencil, the last step without SCENE's dead depth), then the five checks alone with each word at 0 | the units' pictures (each unit's own A/B) |
| `rd_check_record_runs` | the lightning at a 640x448 window: five runs of the recorded units' start-up checks (`ICO_RD_CHECKS_ONLY`) with the record file (written, taken, not taken after a bad end, two recorded failures kept and a tests' word running its test, another build) | each unit's hit, miss, key change, bad end and recorded failure (the CPU `rd_check_record`'s fakes), | the units' pictures (each unit's own A/B), a device loss's rerun (`ICO_LOSS_ROW` keeps the units off) |
| `rd_adreno_ab`, `rd_adreno_edge_ab`, `rd_adreno_probes_ab`, `rd_adreno_mbprobes_ab` | the title's dark frame: its module, LRZ and Z write rows; the lightning's MBEDGE row alone (`edge`); the nine probe rows (`probes`); the motion blur's eight probes and the constant form's run (`mbprobes`); one script, `-DPART`, each run naming its rows | the lightning's other rows and constant form run, fx-adreno (its words all held by the title's frame) |
| `rd_bench_pic_ab` | the phone's play frame at the phone's path at half size (1182x540: the same 102 candidates and 56 exact, a quarter of the pixels a replay) with the picture check's two rounds (`ICO_RD_BENCH_PIC_ROUNDS=2`, read by `rd_replay_tool` alone: every exact candidate's picture twice against the baseline's, the fake's difference at every second application still caught), the why's condition step over three factors (`ICO_RD_BENCH_WHY_FACTORS=3`, `rd_replay_tool` alone: the fake's verdict "no factor" the same) | 2364x1080; the picture check's rounds three and four; the why's other factors (each six rounds of two replays); `rd_pixel`'s dump at the tool's own setting (it asserted nothing the frame does not; the dump's fixture left the test Not Run in a build without `rd_pixel_test`) |
| `rd_crack_straight_ab`, `rd_crack_straight_sabotage` | a fixture a setting and entry: p4xl 4761 (22) and the title (32), phone 4761 (22) and the lightning (32), desk3x 4761 (22); the crack straight check alone; no `--present` (DISPLAY compared holds the presenter's picture) | fx-163-blended (its entries the others give), the title and the lightning where the other gives the same entry |
| `rd_stencil_ab` | fx-shadow-wide, fx-opening-sun (the most stores and loads cut) and fx-mali-frame (issue 179's) at both settings; no start-up check (the cut is forced by its switch in both); no `--present` | fx-opening-dark, fx-maingate, fx-phone-4657 (the counts fx-shadow-wide gives) |
| `rd_late_pass_ab`, `rd_late_pass_gl` | every fixture at every setting; no start-up check (the late pass is no check's unit); no `--present` (DISPLAY, byte for byte or within VD-31's bound, holds the presenter's picture) | PRESENT |
| `rd_floor_ab` | fx-deja (every floor row: fx-shadow-wide's and A10) at 1520x720; no start-up check (no floor row is a check's unit) | fx-shadow-wide, 3040x1440 |
| `rd_bench_ab` | the two fixtures at the phone's path at half size (1182x540); the first again at the tool's own setting in place of `rd_pixel`'s dump (`rd_pixel`, 139 s, is not its setup); no start-up check (the bench's own path is asserted, not the units' variants) | 2364x1080, `rd_pixel`'s dump, the variants of the units the checks arm |
| `rd_adreno_ab`, `_edge_ab`, `_probes_ab`, `_mbprobes_ab`, `rd_adreno_rej_ab` | every fixture and row at the Pixel 4 XL's path at half size (1520x720: the same rows offered and the same lines; the start-up checks kept, the motion blur's edge row needs them) | 3040x1440 |
| `rd_gles_ab_fall`, `_upload`, `_targets`, `_record_tex`, `_buffer_tex`, `_prepass_default`, `rd_gles_ab_record_check`, `_first`, `_again` | as before, with no start-up check on either side (`-DCHECKS=none`: each twin is one OpenGL ES mechanism; `rd_gles_ab` itself runs every check and compares the units' entries) | the units' entries in the twins |
| `rd_release_mali_gate`, `_enh`, `_full` | one setting a test (1x, Enhanced 2x, the window's size), every arm, the list's first fixture | four frames (`-DALL=1` replays them) |

A test whose settings each need a run of their own and still took over two minutes is registered
as shards over one script: the script takes `-DSETTINGS=<names split by spaces>` (its default every
setting, as a by-hand run gives none) and holds its over-the-list requirements for the settings it
ran, so the shards together assert what the whole run did; `-DALL=1` replays a list's frames the
short form leaves out. The lavapipe half of a merge check runs `-j1`, so shards shorten each test,
not the half; the suites' `--parallel 4` runs them side by side.

The sabotage twins replay the list's first fixture; `rd_zero_cut_selftest` and
`rd_zero_cut_sabotage` the first fixture (their verdict is the device's). `rd_native_selftest`
keeps the game's order with only the volumes' entry's check of the table; the native draw's, the
blend's, the VU checks and the fog's are bracketed outside it and run.

### The bench's tests

The rc bench is not part of a release (the owner: a test that could affect players stays in the
gate). A test that holds only the bench's own bookkeeping carries the ctest label `bench`
(`port/render/rd_bench.cmake`, `port/platform/CMakeLists.txt`): every gating split leaves it out
(`tools/ci_shard.py split --exclude-label bench`, and `tools/ci_costs_update.py plan` by default),
the `bench` job runs it on the `linux-x64` build without gating, and a local whole check runs it as
any other test (they matter before a release candidate is built). The label's tests and why:

| test | what it holds |
| --- | --- |
| `rd_bench` | `rd_bench.c`'s class masks over a hand-built frame; `rd_bench.c` is linked by the bench's tool and the rc program alone |
| `bench_plan` | `bench_plan.c`, `bench_pic.c`, `bench_live.c`: compiled into the program only with `ICO_RC_TOOLS`, and into `rd_replay_tool` |
| `bench_held` | `bench_held.c`, the rc build's held frames (the program only with `ICO_RC_TOOLS`) |
| `flick_watch`, `flick_watch_mutant` | `flick_watch.c`'s rule, compiled into the program only with `ICO_RC_TOOLS` |
| `cut_watch`, `cut_watch_mutant` | `cut_watch.c`'s rule, compiled where `flick_watch.c` is |
| `rd_bench_ab` | every variant ran and every switch put back after a bench run: the bench's own state |
| `rd_bench_lamp_undo_ab` | the lamp frames' undoings (`rd_bench_pipes.c`, `rd_bench_undo.c`), which only `rd_bench.c` references |
| `rd_post_cost_ab` | the cost split's modes (`rd_post_cost.c`), off in every build but on the bench's rows; its picture check holds those rows alone |
| `rd_aura_cost_ab` | the same for the aura's and list 11's split (`rd_aura_cost.c`) |
| `rd_cost_split_ab`, `rd_cost_split_glow_ab`, `rd_cost_split_lamps_ab` | the same for list 3 and list 0, for the glow, and for a lamps frame's glow (`rd_cost_split.c`), and the traffic line |
| `rd_floor_ab` | the floor's rows and account (`rd_floor.c`), on the bench's rows alone |
| `rd_adreno_ab`, `rd_adreno_edge_ab`, `rd_adreno_probes_ab`, `rd_adreno_mbprobes_ab` | the adreno rows (`rd_adreno_rows.c`), on the bench's rows alone |
| `rd_vfetch_ab`, `rd_gles_vfetch_ab` | the vertex fetch rows (`rd_vfetch_rows.c`), on the bench's rows alone, on Vulkan and on OpenGL ES |
| `rd_why_ab` | the why's steps (`rd_bench_why.c`, in `rd_replay_tool` alone) |
| `rd_live_held_ab` | the live check's held bytes written back (`rd_live_held.c`, off unless the live check turns it on); the threaded picture against its quiet redraw stays held by `rd_live_pic_ab` |
| `rd_flick_ab` | the flicker watch (`rd_live_flick.c`, which no release program links) |
| `rd_flick_lone` | the flicker watch's lone pictures on lavapipe and llvmpipe, and on llvmpipe two pictures shown in turn and a steady pan (`rd_live_flick.c`, which no release program links) |
| `rd_cut_ab` | the cut watch (`rd_live_flick.c`, `cut_watch.c`) |

The bench's tests that stay in the gate, because an assertion of theirs holds a release's path:

| test | the release path it holds |
| --- | --- |
| `rd_bench_pic_ab` | its exact candidates' pictures (among them play's clear cut and the crack fill's early leave off) the baseline's bytes on its frames |
| `rd_bench_hist_ab` | every exact candidate's picture on a motion blur frame at Original 4:3, with the history written back |
| `rd_live_pic_ab` | the picture play draws with the render and submit threads on is its quiet redraw's bytes |
| `rd_native_live_ab` | the native draw, on in a release, against the reference path inside its gate |
| `rd_nodual_bench_ab_local`, `rd_nodual_bench_ab_plain` | the runs as a device without dual-source blending (`ICO_VK_FAKE_NO_DUAL=1`) give the dual-source picture's bytes |
| `rd_shadow_uncap_ab` | the cap held by default, and the levels against the CPU reference |
| `rd_plain_cost`, `rd_vis_cost`, `log_cost` | the costs of play's paths (the plain draw, the culling, the logging), not the bench |
| `diag179_plan` | its pure parts, which `rd_vu_compact.c` reads in every build |

`rd_diag179_*` are registered only in an `ICO_DIAG179_HOST_TEST` build folder, in no CI suite.

## Release process

A push to main restarts every CI job, so a release pushes once, after every test that can run
locally has run. The maintainer's scripts for it are in `build-host/tmp/release/` (outside the
repository, like the rest of `build-host/`); each prints its usage when run without arguments. The
sequence:

1. **Each package at its merge.** `merge-check.sh <branch> "<regex>"` merges the package branch
   into the integration branch's worktree (`INT_WT`), builds `all tests` in its own build
   directory `build-host/int-linux-x64` (configured once from that worktree with the `linux-x64`
   preset and `-DICO_LINK_EXE=ON`, no disc when the worktree has no `baserom/`) and runs the
   package's own tests: the CPU half of the regex (every label but `render`, `rhi`, `gl`, `vk10`,
   `vk11`, `mali`) at `-j2`, then the lavapipe/llvmpipe half at `-j1`, the six game-starting tests
   left out. A failed build, a failed test or a regex that selects nothing resets the integration
   branch to its commit before the merge: the package goes back to its author with the log, and
   no other package waits on it.
2. **The new tests under the sanitizers.** `asan-new-tests.sh "<regex>"` builds the
   `linux-x64-asan` preset (CI's asan suite: gcc 14, `-O1`,
   `-fsanitize=address,undefined -fno-sanitize-recover=undefined`, the program linked) from the
   integration worktree into `build-host/int-linux-x64-asan` and runs the named tests the same
   two ways, so CI's asan shards are never a new test's first UBSan run. The regex is every test
   the release added or changed.
3. **The chain, once.** With main at the integration branch, `chain.sh <tag>` builds main's
   `linux-x64`, runs `gate.sh` (every test but the game-starting ones as two `ctest` runs at the
   same time: the lavapipe half at `-j1` and the CPU half at `-j3`, which share no
   `RESOURCE_LOCK` and no fixture; then the native-frame gate-a and the `--pass-dump` byte
   compare of the corpus; for a release that changes the picture beyond the 4:3 band, also the
   band compare `rd_sideband_ab` over the wide captures and the disc-wide sweep
   `gsb_cull_sweep.*`, whose printed counts are lowered into `tools/sweep_baseline.txt` when they
   fall), then the window build, `offset_audit` on it and the fortify compile of
   the C files changed since the last tag. On the cost data of 2026-11-03 (the suite 10,215 s at
   `-j1`; the lavapipe half 96 % of it by CI's asan times) the lavapipe half is the chain's length,
   about 2.7 hours at `-j1`; the CPU half ends within minutes. `LVP_J` sets the lavapipe half's
   parallelism: CI runs the whole suite at `--parallel 4` on a 4-core runner in about 55 minutes,
   so `LVP_J=3` brings the chain toward an hour where the machine has the memory for three
   lavapipe tests at once.
4. **One push.** Every fix found in steps 1 to 3 is collected first; the push gate
   (`build-host/tmp/push-check.sh`) passes; main is pushed once. A fix is never pushed while
   another is still expected, since each push restarts CI.
5. **CI.** About 30 minutes a run with the shards ([The CI shards](#the-ci-shards)): the
   longest job is an `asan` shard. The release waits for main's run to finish green, every job
   counted: the Apple jobs green on main before the release (the `apple` matrix, `macos` and
   `ios`, the same build and packaging the release's Apple packages run does). A branch's Apple builds
   can be seen before it reaches main with the check-only dispatch
   (`gh workflow run ios.yml -R nathanialf/ico-pc --ref <branch> -f check_only=true`, the branch
   pushed first) and, earlier still, `tools/apple_precheck.py` on this host
   ([../BUILDING.md](../BUILDING.md#continuous-integration)).
6. **The release.** No release is visible before its sixteen files are on it. The packages from
   the release commit; the tag pushed; `gh release create --draft` with the seven local files (a
   draft is seen only by those with push access); `tools/release_assets.py build <tag>`
   dispatches `ci.yml` (its `linux-arm64` job: the six arm64 files) and `ios.yml` (the IPA and the
   macOS zip and dmg, a second build of a platform in the same run when the first did not
   succeed) on the tag, watches both runs and dispatches a workflow again, at most twice, when its
   run ended without its files; both attach to the draft. `release_assets.py check <tag> --draft`
   then finds all sixteen files of `tools/release_assets.txt` on the draft, and only then
   `release_assets.py publish <tag>` (the same check, the tag on GitHub, no run still going)
   publishes it. A macOS runner that never comes or a build that fails three runs stops the script
   with nothing published, naming each missing file; the maintainer decides (run `build` again,
   or wait). Before the first release with changed workflows, `release_assets.py rehearse` runs
   the same path on main against a throwaway draft and deletes it
   ([../BUILDING.md](../BUILDING.md#packages)).
7. **After the release: the Android state tables.** The release's own table is added
   (`tools/state_legacy_table.py build --record 3` from the package's staged library and link
   map), and the table that was the newest until then is built again with `build --hashes-only`
   (it drops its symbol file for its namesakes file) and keeps its `taken.z` (`taken --apk` from
   its APK when the rebuild dropped it); it also keeps its `locals.z`, which the table before it
   now drops (`build --hashes-only` for that one too). The `state_legacy_tables` ctest
   (`state_legacy_table.py check`) fails while any of this is forgotten: only the newest
   release's table may hold a symbol file, only the two newest a `locals.z`. The whole procedure:
   [`port/state_legacy/README.md`](../../port/state_legacy/README.md).
