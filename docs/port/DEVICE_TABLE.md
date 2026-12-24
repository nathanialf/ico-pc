# The device table

One list of hardware rows (`port/rhi/rhi_device_table.c`, `rhi_device_table.h`). A row matches a
device's identity and sets renderer-internal technical choices: a path, a workaround, an attempt on
or off. It never sets a player setting: no Options item, resolution, aspect, frame rate or effect
is a choice. Capabilities (what the device offers) and self-tests (what a start measures) decide
everything else at their call sites, and the `[dev]` keys and the tests' environment overrides
stay there too.

## Files

| File | What it holds |
| --- | --- |
| `port/rhi/rhi_device_table.h` | The identity, the choices and their values, the row and setting structs, the evaluation, the start-up lines and the summary clause. |
| `port/rhi/rhi_device_table.c` | The rows, the matcher, the defaults, the tests' fakes, the lines. Pure C: no Vulkan, SDL, I/O or environment. |
| `port/rhi/rhi_device_table.cmake` | The library `ico_device_table` (linked PUBLIC by `ico_rhi`, every backend library, `ico_platform` and `ico_thread`, which holds the attempt ledger) and its three tests; the pure predicates' tests link it too. |
| `port/rhi/vk/vk_device_table.c` | The Vulkan backend's one evaluation of the picked device with the tests' fakes (`g_vkr.devTable`), and its start-up lines. |
| `port/rhi/gl/gl_device.c`, `d3d11/d3d11_device.c`, `d3d12/d3d12_device.c` | The other backends' evaluation (no fakes) and start-up lines, after their device line. |
| `port/platform/memory_floor.c`, `present_fallback.c`, `window_present_fallback.c`, `android/gpu_driver_android.c`, `attempt_ledger.c` | The platform's reads: the free-memory floor's driver class, the present fallback's drivers, FIFO from the first swapchain, the Android build's stock driver hint, and the attempt ledger's words where no row holds. |
| `port/render/rd_device_rows.c`, `rd_device_rows.h` | The renderer's reads: `rd__device_value` (in `rd_profile.c`) gives a choice of the current device, or with no device the backend's defaults; the renderer's pure predicates that keep their signatures. |
| `port/rhi/test/rhi_device_table_test.c` | The table's own rules, the lines of five devices, and the list below (`--docs`, `--check-docs`). |
| `port/rhi/test/rhi_device_table_equiv_test.c`, `rhi_device_table_ref.inc` | The proof that the table changes no behaviour (below). |

## The identity

What a row can match (`RhiDeviceId`): the backend, the build's OS (`__ANDROID__`, `ICO_IOS`,
`_WIN32`, `__APPLE__`, else Linux), MoltenVK (`RhiLimits.moltenvk`, the tests'
`ICO_VK_FAKE_LIMITS=moltenvk` included), a driver package the Android build loaded, the PCI vendor
and device ids, the Vulkan driver id, the device's Vulkan version, the device name and
`RhiLimits.driverText`. A row may also match on four derived facts, which are choices resolved
before the choices it sets: `TILER`, `TILE_PHONE`, `PROFILE_CLASS` and `TILE_CLASS`.

No row is keyed on a phone model or SoC. Two rows are keyed on a GPU name (`mali-g52`,
`powervr-dxt-48-1536`), and two on the OS alone (`android`, `ios`), as the rules they replace are.

"Qualcomm's own driver" is tested three ways, each kept as it is: by its id (vendor 0x5143, driver
id 8 or 0), by its text (vendor 0x5143, driver id not 18, neither Mesa nor Turnip in the driver
text), and by the vendor alone (`qualcomm-vendor`, `adreno`). The Turnip test (driver id 18, or
Turnip in the text) has no vendor test. They differ only on identities no log has shown (a driver
id of 0 with Turnip or Mesa in the text, the vendor through MoltenVK); unifying them is a change of
behaviour for those, left for a later release with its expected differences.

The profile's tile-based columns follow the profile class, while `TILER` follows the vendor list
and Android. They differ under MoltenVK on an Intel or AMD Mac: the class is Apple (tile-based
columns on), `TILER` is off (the desktop's MSAA, late pass, cull and fog order). That split is
kept.

## Resolving a choice

Every choice is resolved in its order (`RhiDeviceChoice`):

1. The matching rows that set it are collected.
2. If they all give the same value, there is no conflict; the first in table order is named the
   setter.
3. Otherwise the row that lists every other one of a different value in its `overrides` wins
   (`adreno-740-qualcomm` over `turnip`, `turnip-adreno` over `adreno`, `powervr-dxt-48-1536` over
   `powervr`, every class row over `other-tiler`).
4. Two matching rows of different values without a link are an error of the table:
   `rhi_device_table_equiv` fails on any identity of its matrix where that happens, naming both.

A row is in force when one of its settings is the value the choice took; a row that matched with
every setting overridden (`other-tiler` beside a class row) is named apart in the start-up line.

With no row, a choice keeps its default (the list below), which is today's behaviour on a device
without a row.

## The tests' fakes

The table reads no environment. The backend hands it the fakes it reads (`RhiDeviceFakes`, parsed
by `rhi_device_fakes_parse` as each call site parsed its variable before the table), each with its
exact scope: `ICO_VK_FAKE_VENDOR` (the tile-based phone, and the subpass class's Arm and Qualcomm
parts, not over the Intel row), `ICO_VK_FAKE_PASS_ROW=qualcomm`, `ICO_VK_FAKE_ADRENO`,
`ICO_VK_FAKE_SERIAL`, `ICO_VK_FAKE_NO_PREPASS` (a row's own words replace it) and
`ICO_RD_VU_COMPACT_ARM` (the Mali-G52's compaction class and its default). The Vulkan backend
reads the first five once, when the device is picked (`vk_device_table.c`); `ICO_RD_VU_COMPACT_ARM`
is the renderer's, read where the compaction decides (`port/render/rd_vu_compact.c`). The other
backends have no fakes. The start-up lines come from that one evaluation: a row's line says
"replaced by <variable>, a test" where a fake changed its value.

## The start-up lines and the summary

At device creation every backend evaluates the table once (`rhi_device_table_start`: the current
device's choices, `rhi_device_table_current`) and prints, after its device line:

```
rhi_vk: device table: <name> (device vvvv:dddd; driver ID n, version v; Vulkan a.b.c; <OS>): N of the table's M rows: <ids>[; overridden here: <ids>]
rhi_vk: device table: <id> (<what it matches>): <what it sets> (<issue>, <since>; revisit: <condition>); ...
```

one line for each row in force, or the header alone with "none of the table's M rows: every choice
as capability and self-tests decide". OpenGL, Direct3D 11 and Direct3D 12 print the same lines
with their own prefix (`rhi_gl:`, `rhi_d3d11:`, `rhi_d3d12:`) and no driver ID in the header
("(device 10de:1380; D3D11; Windows)"). No row is keyed on them; Direct3D 12's vendor id is 0, so
its header names `vendor-unknown` (the free-memory floor's cautious rule), and a GL driver whose
strings name no vendor does the same.

The header is the line that names the rows; it is a key line of a report's `report.txt`
(`port/platform/report.c`). The renderer's summary line carries their count alone, "device table
rows: 13 of 31 (the start lines name them)" or "device table rows: none of 31": the summary holds
at most 2047 bytes (`diag_host.c` `SUMMARY_MAX_BYTES`), issue 123's tablet filled 1810 of them in
v0.11.6, and the clause of ids would have taken 210 more. `rhi_device_table` builds the longest
summary (that line, the longest GPU name and driver text of every logged device, the clause with
every row in force) and fails with less than 128 bytes left. Example on the Mali-G52 MC2 of issue
179:

```
rhi_vk: device table: Mali-G52 MC2 (device 13b5:74021000; driver ID 9, version 32.1.0; Vulkan 1.1.177; Android): 10 of the table's 31 rows: tile-vendors, android, tiler, tile-phone, arm, arm-android, mali, mali-held, mali-g52, tile-classes; overridden here: other-tiler
rhi_vk: device table: mali-g52 (vendor 0x13B5, not MoltenVK, a device name with "Mali-G52"): the index compaction's Mali-G52 class (issue 179, ...); the index compaction tried by its own start-up test (its lists written by the CPU first), on where it passes (issue 179, ...)
```

## Who reads the table

The Vulkan backend reads its choices from its one evaluation (`g_vkr.devTable`), through the
library's call-site reads (`rhi_device_choice_why`, `rhi_device_pass_rows`,
`rhi_device_subpass_class`, `rhi_device_vu_rows`), which the equivalence test calls too:

| Choice | Call site (`port/rhi/vk/`) |
| --- | --- |
| `TILER` | `vk_device.c` `vkr_fill_limits` (`RhiLimits.tiler`) |
| `TILE_PHONE` | `vk_device.c` `vkr_tile_rule_apply` (the barrier scopes, the submission wait, the loss rung; the line's words still name the vendor through `rhi_tile_vendor_name`) |
| `DYNAMIC_STATE_OFF` | `vk_device.c` (the dynamic depth and blend state; `ICO_VK_FAKE_NO_DYNAMIC` stays there) |
| `MEMORY_BUDGET_OFF` | `vk_device.c` (`VK_EXT_memory_budget`) |
| `PASS_OBJECTS` | `vk_device.c` `vkr_pass_row_apply` (`ICO_VK_LEGACY_PASSES` and `passRowQcom` stay there) |
| `SUBPASS_CLASS` | `vk_device.c` `vkr_subpass_read_decide` (Qualcomm's where its row holds the passes) |
| `ATTACHMENT_READ_OFF` | `vk_device.c` (the rasterization-order attachment read; `ICO_VK_ATTACHMENT_READ` stays there) |
| `PIPE_ROBUST_ASK` | `vk_device.c` (`VK_EXT_pipeline_robustness` with `ICO_RD_VU_SKIN_CHECK` unset) |
| `VU_FALLBACK_PLAIN` (table), `CAREFUL_PIPELINES`, `VU_PREPASS_OFF`, `COMPUTE_RECORD_OFF` | `vk_device.c` `vkr_vu_plain_only` (`RhiLimits.vuFallbackPlain`, `carefulPipelines`, `vuPrepassOff`, `computeStoresOff`) |
| `COMPILER_SERIAL` | `vk_pipeline.c` `vkr_compile_serial_init` |

The pure predicates keep their names and signatures, and build an identity of their arguments to
read one choice (`rhi_device_table_choice`): `rhi_vk_pass_row`, `rhi_vk_pass_row_qualcomm`
(`rhi_pass_row.c`), `rhi_driver_compiler_serial`, `rhi_driver_is_qualcomm_proprietary`
(the table's test by id; `rhi_driver_version.c`), `rhi_tile_phone`, `rhi_tile_vendor_name`
(`rhi_tile_rule.c`). Their tests (`rhi_vk_pass_row`, `rhi_driver_version`,
`rhi_vk_tile_rule`) are unchanged.

The renderer reads the current device's choices (`rhi_device_table_current`, the backend's one
evaluation with its fakes) through `rd__device_value` (`port/render/rd_device_rows.h`). Every
backend zeroes its limits at `rhi_init` and `rhi_shutdown` and fills them after the evaluation, so
while the limits are zero (no device: before the start, after the end, a run without a GPU) it
gives the backend's defaults, which are what the old rules read from the zeroed limits (a desktop
class, no tile-based GPU, no phone), whatever evaluation an earlier device left.

| Choice | Call site (`port/render/`) |
| --- | --- |
| `PROFILE_CLASS` | `rd_profile.c` (the profile's class and its words; `rd__profile_adreno`, `rd__profile_powervr`) |
| `TILER` | `rd_profile.c` (`RdProfile.tiler`) |
| `TILE_CLASS` | `rd_profile.c` `rd__profile_tile_class` (the lamps' fill-paste check and their words) |
| `TILE_COLUMNS`, `BLUR_FOLD_OFF` | `rd_profile.c` `rd__profile_init` (glow fold, uint views, local reads, aura box, pass area, pass cut, shadow merge, menu text at scale 2; the blur fold) |
| `LAMPS_MS`, `LAMPS_FILLPASTE`, `LAMPS_AREA` | `rd_lamps.c` `rd__lamps_init` (`rd__lamps_default_bits_of`, with Vulkan, the pass area and the release's `RD_LAMPS_MS_DEFAULT` and `RD_LAMPS_FILLPASTE_DEFAULT`), the 4-sample pass's class |
| `FILL11_CLASS` | `rd_fill11.c` `classOk` |
| `SHADOW_TILE_CLASS` | `rd_shadow_tile.c` (with `RD_SHADOW_TILE_DEFAULT`) |
| `STENCIL_CUT` | `rd_stencil_selftest.c` (the self-test still decides) |
| `VU_COMPUTE_CLASS` | `rd_vu_record.c` (the PowerVR class and the measured device; `ICO_RD_VU_COMPUTE_CLASS` and `RD_VU_COMPUTE_CLASS_DEFAULT` stay there) |
| `NO_VOLUME_CLASS`, `NO_VOLUME_BREAK` | `rd_no_volume.c` `classBase`, `breakMeasured` (with `RD_NO_VOLUME_DEFAULT`, `RD_NO_VOLUME_BREAK_DEFAULT`) |
| `COMPACTION_CLASS` | `rd_vu_compact.c` (the DXT; the class and its two defaults by the rows `mali-g52` and `powervr-dxt-48-1536`, `RD_VU_COMPACT_ARM_DEFAULT` and `RD_VU_COMPACT_DEFAULT` defined in `rhi_device_table.h`; `ICO_RD_VU_COMPACT_ARM` read there) |
| `SKIN_CHECK_DEFAULT`, `SKIN_AS_BEFORE` | `rd_vu_skin_check.c` (with a window; `ICO_RD_VU_SKIN_CHECK` stays there) |
| `VU_FALLBACK_PLAIN` (Turnip) | `rd_pipeline.c` `rd__vu_set_choose` (the turnip row's words; the test is `rd__driver_is_turnip`) |
| `MSAA_MAX4` | `rd_core.c` `rd_aa_supported_mask` |
| `SCENE_CAP_4096`, `MSAA_BUDGET`, `SHOT_LATE` | `rd_present.c` |
| `UBER_AUTO` | `rd_uber.c` (`[dev] uber = auto`; no row sets it since v0.12.7: the `tiler` row set it from v0.10.0 to v0.12.6, and the first device log with it on, issue 253's Mali-G31, showed every lean entry refusing its keys: the file's header, "Auto") |
| `FOG_ORDER_TILER` | `rd_fog_path.c` |
| `PRESENT_FREE` | `rd_submit_thread.c` `rd__submit_thread_start` (the GPU's end first, `rd_submit_thread.h`: with the frame slots apart only; the tests force it with `rd__submit_test_gpu_first`) |
| `ONE_AT_A_TIME` | `rd_submit_thread.c` `rd__submit_thread_start` (one picture on the GPU at a time and the ahead order held off, `rd_submit_thread.h` "one picture on the GPU at a time"; row `arm-android` only; the tests force it with `rd__submit_test_one_at_a_time`) |
| `NARROW_SCOPES` | `rhi_tile_rule.c` `rhi_tile_rule` through `vk_device.c` `vkr_tile_rule_apply` (v0.11.3's narrow barrier scopes and upload order on a tile-based phone GPU, `rhi_tile_rule.h`; row `powervr-android` only; a start after a lost one takes the wide scopes back; `ICO_VK_FAKE_VENDOR` gives the faked vendor's Android value, `ICO_VK_FAKE_SCOPES` still overrides) |
| `COMP_TWO_PASS` | `rd_profile.c` `rd__profile_init` (`RdProfile.compTwoPass`, read by `rd_comp_spec.c`: the shadow composites' own entry through the two-pass blend, behind its start-up self-test; row `mali` only; `ICO_VK_FAKE_VENDOR` gives the faked vendor's value, and the tests' `ICO_RD_COMP_SPEC=1` or `sabotage` takes it on any class) |
| `NATIVE_DRAW` | `rd_native.c` `rd_native_draw_mode` (the native draw of the world meshes on by default where a row sets it, held until its own start-up check passes, held during the other start-up self-tests, off for a start after a lost one; row `mali` only, the real GPU's: no vendor fake is read for it, so the host's Arm fakes keep it off; every other device has it on by the build's default, in a release and a release candidate alike (the owner's ruling); the tests' `ICO_RD_NATIVE_DRAW` over it) |
| `PRESENT_SCENE` | `rd_profile.c` `rd__profile_init` (`RdProfile.presentScene`, read by `rd_present_scene.c` `rd__present_scene_on`: the present from SCENE on by default where a row sets it; no row sets it: release candidate 25 set it in row `android`, and on the owner's Pixel the right side of the picture flashed at cutscene changes and on the ladder, where the present went between SCENE and DISPLAY from one picture to the next, so it is off on every device until the owner has seen a fix on his phone (the reason kept in `rhi_device_table.c` where the row's setting was); no fake is read for it; off for a start after a lost one; the tests' `ICO_RD_PRESENT_SCENE` over it) |
| `NATIVE_SHARE` | `rd_native_share.c` `rd__native_share_asked` (the native draw's shared vertices of the skinned and later-marked meshes, where the native draw is on: held to the same bytes by its start-up check, off for the run where they differ and for a start after a lost one; row `mali` only, the real GPU's as `NATIVE_DRAW`; the build's default asks for them where no row decides, in a release too; the tests' `ICO_RD_NATIVE_DRAW` asks for them and `ICO_RD_NATIVE_SHARE=0` turns them off) |
| `FOG_EARLY` | `rd_fog_early.c` `rd__fog_early_asked` (the fog drawn inside SCENE's open pass from a copy of the depth taken where SCENE's pass is ended anyway, or with the depth bound after its copy: the same bytes, held until its start-up self-test passes; no row sets it, and it adds nothing: the build's default (`RD_FOG_EARLY_DEFAULT`) has it on in a release and a release candidate alike by the owner's word of 2026-12-05; off for a start after a lost one; the tests' `ICO_RD_FOG_EARLY` over it) |
| `TURN_ALL` | `rd_turn_all.c` `rd__turn_all_asked` (the present drawn turned into the swapchain's image in one pass, the scaled box blit and the overlay too, held to its picture gate by its start-up self-test; no row sets it: on by the build's default, in a release and a release candidate alike (the owner's ruling); off for a start after a lost one; the tests' `ICO_RD_TURN_ALL` over it) |
| `MBLUR_PASS` | `rd_mblur_pass.c` `rd__mblur_pass_asked` (the motion blur drawn inside SCENE's open pass by a constant-factor blend where the pass cannot read its own colour, held to its picture gate by its start-up self-test; no row sets it, so it is off in a release, and off in a release candidate too (it priced slower than the swap on the Adreno 640), which runs its self-test for the bench's priced row; its gate does not hold on the shown picture (the effects after it take its one-sided level up to 3 on the host A/B) and its self-test refuses it there, so no row may set it; off for a start after a lost one; the tests' `ICO_RD_MBLUR_PASS` over it) |
| `AURA_MOVE` | `rd_aura_move.c` `rd__aura_move_asked` (the aura's small passes drawn at the shadow break and its paste inside SCENE's open pass by a single-source blend where the pass cannot read its own colour, held to its picture gate by its start-up self-test; no row sets it, so it is off in a release, and off in a release candidate too (it priced slower than its break on the Adreno 640), which runs its self-test for the bench's priced row; off for a start after a lost one; the tests' `ICO_RD_AURA_MOVE` over it) |
| `MBLUR_LOCAL` | `rd_mblur_local.c` `rd__mblur_local_asked` (the motion blur on the local read by its own entry, `fx_local_mblur_ps`: the same bytes as `fx_local_ps`, held until its start-up self-test passes; the row `mali` sets it, every other device has it off in a release and on in a release candidate by `ICO_RC_TOOLS`; off for a start after a lost one; the tests' `ICO_RD_MBLUR_LOCAL` over it) |
| `NATIVE_VTXPOS` | `rd_vtx_pos.c` `rd__vtx_pos_asked` (the native draw's position-only stream and its grids' shared vertices, where the native draw is on: the same bytes, held by the native draw's start-up check and off for the run where they differ, off for a start after a lost one; no row sets it: on by the build's default, in a release and a release candidate alike (the owner's ruling); the tests' `ICO_RD_NATIVE_DRAW` asks for them and `ICO_RD_VTX_POS` is over it) |
| `AA0_PAIRS` | `rd_aa0_pairs.c` `rd__aa0_pairs_asked` (the softening's SCENE into AA0 with the area box's whole-weight neighbours on x fetched by one bilinear tap each, held to its picture gate (one level) by its start-up self-test; no row sets it: on by the build's default, in a release and a release candidate alike (the owner's ruling); off for a start after a lost one; the tests' `ICO_RD_AA0_PAIRS` over it) |
| `MBLUR_TWO_TAPS` | `rd_mblur_forms.c` `asked` (the motion blur's DISPLAY read by two hardware bilinear taps, one a row, the GS's down step in integers: the same bytes where the device's filter returns a row's lerp to better than 1/32 of a level, held to the same bytes by its start-up self-test; no row sets it, so a release has it off until the owner rules and a release candidate has it on by `ICO_RC_TOOLS`; off for a start after a lost one; the tests' `ICO_RD_MBLUR_TWO` over it) |
| `AA0_QUADS` | `rd_aa0_quads.c` `rd__aa0_quads_asked` (the softening's SCENE into AA0 with the area box's whole-weight 2 x 2 blocks fetched by one bilinear tap each, held to its picture gate (one level) by its start-up self-test; no row sets it, so it is off in a release, and off in a release candidate too (it priced slower than the pairs on the Adreno 640), which runs its self-test for the bench's priced row; off for a start after a lost one; the tests' `ICO_RD_AA0_QUADS` over it) |
| `MBLUR_GATHER` | `rd_mblur_gather.c` `asked` (the motion blur's DISPLAY read by three gathers, one a colour channel, at the corner the GS bilinear's four taps share, in its own entry `fx_mblur_gather_ps`: the same texels, so the same bytes, held to them by its start-up self-test; an RGB24 texel only; no row sets it, so a release has it off until the owner rules and a release candidate has it on by `ICO_RC_TOOLS`; off for a start after a lost one; the tests' `ICO_RD_MBLUR_GATHER` over it) |
| `AA0_FIXED` | `rd_aa0_fixed.c` `rd__aa0_fixed_asked` (the softening's SCENE into AA0 by the area box's taps loaded at fixed offsets, through entries of their own at the steps the Pixel 4 XL logs (`rd_a1x_form.c`): the same bytes, held byte for byte by the start-up self-test; no row sets it, so a release has it off until the owner rules and a release candidate has it on by `ICO_RC_TOOLS`; off for a start after a lost one; the tests' `ICO_RD_AA0_FIXED` over it) |
| `A1X_FORMS` | `rd_a1x_form.c` `rd__a1x_form_asked` (the softening's SCENE into AA0 by one entry a form of the area box, the loads and the pairs entries in place of `sprite_a1x_ps`'s run-time arms, held to its bytes by their start-up self-test; no row sets it, so a release has it off until the owner rules and a release candidate has it on by `ICO_RC_TOOLS`; off for a start after a lost one; the tests' `ICO_RD_A1X_FORM` over it) |
| `FOG_EARLY_OFF` | `rd_fog_early.c` `rd__fog_early_asked` (fog early held back where a row sets it, and with it the fog's depth read in place, `rd_fog_ro.c`, which rides it: SCENE's depth copied at the fog and the fog drawn in a pass of its own as before, no start-up self-test of its own run; row `mali-held` only, the real GPU's, no vendor fake read; the start line ends "the device table's FOG_EARLY_OFF, row mali: held back on this device, ..."; the tests' `ICO_RD_FOG_EARLY` over it) |
| `RO_STENCIL_OFF` | `rd_ro_stencil.c` `held` (a read-only pass's stencil loaded as before where a row sets it, neither `LOAD_OP_NONE` nor the layout `DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL` with a `DONT_CARE` stencil load; row `mali-held` only, the real GPU's; the start line says "off (the device table's RO_STENCIL_OFF, row mali: ...)"; the tests' `ICO_RD_RO_STENCIL` over it) |
| `REDUCE_WINDOW_OFF` | `rd_reduce_window.c` `rd__rwin_on` (the reduction drawn into DISPLAY and then the present, as before, where a row sets it, not into the window's image in the present's pass; row `mali-held` only, the real GPU's; the start line ends "off (the device table's REDUCE_WINDOW_OFF, row mali: held back on this device)"; the tests' `ICO_RD_REDUCE_WINDOW` over it) |
| `CLEAR_DUE_OFF` | `rd_clear_due.c` `asked` (AURA_WORK's lazy clear drawn at the replay's start where a row sets it, its clear-only pass kept, its start-up self-test not run; row `mali-held` only, the real GPU's; the line "pass cut: the lazy clear pended at the first touch: off (the device table's CLEAR_DUE_OFF, row mali: ...)"; the tests' `ICO_RD_CLEAR_DUE` over it) |

The release-wide switches the renderer ANDs with a class (`RD_LAMPS_MS_DEFAULT`,
`RD_LAMPS_FILLPASTE_DEFAULT`, `RD_SHADOW_TILE_DEFAULT`, `RD_FILL11_DEFAULT`,
`RD_VU_COMPUTE_CLASS_DEFAULT`, `RD_NO_VOLUME_DEFAULT`, `RD_NO_VOLUME_BREAK_DEFAULT`,
`RD_LATE_DEFAULT`) stay in their files: the rows hold the class, the call site the switch, and the
table never reads their values (unlike the compaction's two, which are the rows' values).

`VU_FALLBACK_PLAIN` (the `adreno-740-qualcomm` row and `turnip`) decides more than the modules: a
device it puts on the plain set has no side bands, and its skinned draws keep the PS2's region
drops under the camera rule (`g_rd.vuNoBeside`, issue 163). Its static meshes and grids
take the camera rule there as everywhere (issue 123's right wall;
`port/render/rd_plain_camera.c`, the attempt ledger's row `the camera rule for static meshes on
the plain set`): the choice's value and words are unchanged, so the table, its rows and
`rhi_device_table_equiv` are too. The tests put lavapipe on that reading with
`ICO_RD_VU_PLAIN=row` (the renderer's, not one of the table's fakes: the plain set by `[dev]` with
the row's drops; ctest `rd_plain_camera_ab`).

Two readers still read the profile's `TILER` fact (`RdProfile.tiler`, which the table sets) rather
than their own choice: `rd_late_pass.c` (`LATE_PASS_TILER`) and `rd_vis.c` (`CULL_FRUSTUM`). Their
tests set `RdProfile.tiler` by hand to stand for a tile-based GPU (`rd_vis_test`, and the
tile-based pipeline sets of `rd_state_test` and `rd_pixel_test`); reading the choice would change
what those tests see. The values agree on every identity (`rhi_device_table_equiv`).

The renderer's pure predicates keep their names and signatures and read the table on an identity
of their arguments (`rd_device_rows.c`): `rd__driver_is_turnip` (the table's Turnip test),
`rd__profile_vendor_adreno` (`PROFILE_CLASS` on a Vulkan identity of that vendor),
`rd__vu_class_measured` (`VU_COMPUTE_CLASS` on an Imagination identity of that name). Their tests
(`rd_state`, `rd_vu_skin_check_judge` and the rest of `rd_vu_skin_check_test`, `rd_smallcuts`) are
unchanged.

The platform reads its choices through pure predicates that keep their names and signatures and
build an identity of their arguments (the vendor id, the Vulkan driver id and
`RhiLimits.driverText`, which the window and the diagnostics hand them from `rhi_limits()`), so
their tests (`memory_floor`, `present_fallback`) are unchanged:

| Choice | Call site (`port/platform/`) |
| --- | --- |
| `MEMORY_FLOOR_CLASS` | `memory_floor.c` `ico_memory_floor_driver` (asked by `diag_host.c` `ico_diag_set_memory_floor_driver`, which keeps the class it is handed: the floor's cap, and whether a stop carries over to the next start; `[dev] pipeline_memory_floor_mb` stays over it) |
| `FALLBACK_ELIGIBLE` | `present_fallback.c` `ico_present_fallback_driver_eligible`, the first test of `ico_present_fallback_gate` |
| `FALLBACK_SWITCH` | `present_fallback.c` `ico_present_fallback_qualcomm_own`: the gate's yes, or its "other" on an eligible driver (`[dev] present_fallback`, vsync, the mailbox mode and the backend stay the gate's own terms) |
| `FIFO_FROM_START` | `present_fallback.c` `ico_present_fallback_start` (with the mode and vsync), and through it the question `window_present_fallback.c` hands the Vulkan backend for its first swapchain (`fifo_start_now`, with `rhi_limits()`'s driver id) |
| `TURNIP_NOTE` | `android/gpu_driver_android.c` `on_stock_qualcomm` (the Android build's OS, the driver package the window names, the device's vendor id): the hang and loss boxes' sentence about a Turnip package |

The attempt ledger (`attempt_ledger.c`, in `ico_thread`) takes from the table the words of a row
of its own where no table row sets the choice on the device, `rhi_device_choice_na_words`, each
the phrase its decider held before, byte for byte (the third column of the choices' list below):
`PASS_OBJECTS` (the row "Qualcomm passes as VkRenderPass objects"), `VU_COMPUTE_CLASS` ("VU record
by compute on the PowerVR"), `NO_VOLUME_CLASS` ("no-volume break") and `COMPACTION_CLASS` ("index
compaction", whose other-class words are an "off by default"). Where a row holds, the ledger's
reason is the row's own (`RhiLimits.passObjectsRow`: the setting's reason).

Left where they are, and why:

- `port/platform/window_host.c` and `diag_host.c` are not touched (both are close to the 262,144
  byte cap on a source file). They hold no device rule of their own: `diag_host.c` asks
  `ico_memory_floor_driver` and keeps its answer, and `window_host.c` reads `RhiLimits.tiler` for
  the performance lines' words and hands `ico_gpu_driver_android_device_up` the driver package.
- Words only, no decision: `gpu_driver.c` (the last-seen file's "Qualcomm" and "Turnip" words),
  `window_stall.c` (the phone model in a log line), `window_lines.c` and `window_perf_rank.c`
  (the tile-based words of the performance lines), `memory_floor.c`'s and `present_fallback.c`'s
  line texts ("Qualcomm's own driver").
- The ledger's sentences that name a device inside a longer reason ("the PowerVR D-Series
  DXT-48-1536: compute dispatches in place of the vertex stores", "the Mali-G52, its own start-up
  test passed") and the compaction's "off by default on the Mali-G52: ..." stay in
  `attempt_ledger.c`: the last is also the `mali-g52` row's reason, but the decider is handed the
  class's default as an argument (its test passes 0 whatever `RD_VU_COMPACT_ARM_DEFAULT` the build
  has), so it cannot read a row whose text follows the build's define.
- The subpass read's two off-by-default sentences (`port/rhi/rhi_subpass_verdict.h`) stay with
  their decider in the RHI, which hands them to the ledger.
- Measured or persisted facts are not rows: the few-cores rule (measured core speeds), the hang
  limits, the pipeline-skip record, the loss ladder, the `[dev] turnip_debug` step (the loaded
  package's library name).

### The units held back on a Mali (row `mali-held`)

Four units are held back on Arm's GPUs under Vulkan by
the row `mali-held` (it matches what the row `mali` matches; a row of its own so each start line
stays under its cap): fog early with the fog's depth read in place (`FOG_EARLY_OFF`), the
read-only pass's stencil forms (`RO_STENCIL_OFF`), the reduction drawn into the window's image
(`REDUCE_WINDOW_OFF`) and AURA_WORK's pended clear (`CLEAR_DUE_OFF`). No fault of theirs was seen
on a Mali: no Mali ran them. They are held back because each changes what the history of the
Mali-G52 of issue 179 says the class is sensitive to, while their gains were measured on the
Pixel 4 XL (an Adreno 640) alone: the passes and the GPU work of the first 3D scene (the
device lost there when that work changed), a start-up self-test's replays of a new form (the device
lost in one), the present path (presents blocked and lengthened when it changed), and the clear
skip's family (wrong textures or geometry on a PowerVR phone, cause not found). That is a guess
from the history, said as one in each setting's evidence; the catalogue, the ranking of every
unit and the reasons are in [RENDER_PERF_4.md](RENDER_PERF_4.md#the-units-held-back-on-mali). Every
other device, the Adreno 640 among them, keeps them as the build has them
(`rhi_device_table_test` checks both). Each comes back on a Mali when a release candidate's log
from one shows it on without a loss (each setting's revisit condition); the host's Mali release
gate (`rd_release_mali_gate`) runs its arms with their words at 0, as the device has them.

## Adding a row

1. **Evidence.** A reporter log or dump whose device line gives vendor:device, driver ID, driver
   version, Vulkan version and OS, and the failure or the measurement. Cite the issue and the
   evidence.
2. **The narrowest match.** The driver id and a version range before the vendor; the device id or
   GPU name before a class; a driver version bound where the vendor's fix is known; a phone model
   only when no GPU or driver field separates the devices, saying why.
3. **Only an existing choice.** A new choice needs a call site, a default equal to today's
   behaviour and a typed value; no Options item can be a choice.
4. **Provenance.** What it sets, the issue, the evidence, the release it comes in and the condition
   to revisit it (the driver version bound where one is known).
5. **The equivalence test.** Its copies stay as they are; the identities whose choices change must
   be the row's own match set, listed in the test as expected differences.
6. **This file.** Run `rhi_device_table_test --docs` and replace the list between the markers; the
   ctest `rhi_device_table_docs` fails on any difference.

## Tests

- `rhi_device_table` (`port/rhi/test/rhi_device_table_test.c`, pure): unique row ids, every
  setting's evidence, release and revisit condition, a row sets a choice once, the attempt
  ledger's words are one line and belong to a choice some row sets, rows read only the
  facts resolved before what they set, every override link names a row it shares a choice with,
  the start-up lines and the summary clause of the Mali-G52, the Adreno 740 on Qualcomm's driver,
  the PowerVR DXT-48-1536, the Intel HD 530 and an RTX 3090 word for word, the clause's cut, the
  noted clause, a row's value by id; the header of WARP on Direct3D 12, a GTX 750 Ti on Direct3D
  11 and llvmpipe on OpenGL; the summary's room (the longest summary leaves 128 bytes or more of
  2047, the longest header and row line fit the report's key line and the start lines' buffer
  with the same margin); `ONE_AT_A_TIME` on Arm's GPUs on Android alone, `NARROW_SCOPES` on
  Imagination's alone and `COMP_TWO_PASS` on the Mali class alone, with `ICO_VK_FAKE_VENDOR`'s
  value for each; `NATIVE_DRAW`, `NATIVE_SHARE` and `MBLUR_LOCAL` on the Mali class alone, the real GPU's under the
  vendor fake; the four held units (`FOG_EARLY_OFF`, `RO_STENCIL_OFF`, `REDUCE_WINDOW_OFF`,
  `CLEAR_DUE_OFF`) from the row `mali-held` on the Mali class alone, the real GPU's, and none of
  them on the Adreno 640 on Qualcomm's driver.
- `rhi_device_table_equiv` (`port/rhi/test/rhi_device_table_equiv_test.c`, pure): copies of every
  rule the table replaces (`rhi_device_table_ref.inc`, each naming its source lines) against the
  table, value and words byte for byte, over about 1.4 million identities (every vendor that sent
  a log and the rest of the tile-based list, the Adreno device ids beside the 740's, the GPU names
  the rows read, twelve driver ids, fourteen driver texts, the Vulkan versions around 1.3.215,
  five OSes, four backends, MoltenVK, a driver package), the tests' fakes in every combination on
  the logged devices, and the profile's run inputs; the pure files the copies come from are linked
  in and compared with them, and they now read the table: the comparison covers the moved
  predicates (`rhi_tile_phone` on every combination of its arguments, `rhi_tile_vendor`, the
  serial rule at any Vulkan version), the Vulkan call sites' reads as the backend composes them
  (the two pass rows, the subpass class with every way its Qualcomm row can apply, the VU rows,
  the serial rule's reason, the fakes' parse), and the one-choice read and the
  backends' evaluation against the whole evaluation on the logged devices on every backend and
  OS; the renderer's reads as its call sites compose them (`port/render/rd_device_rows.c` linked
  in: the class and its Adreno and PowerVR tests, the tile class and columns, the lamps' three
  classes with and without a device, the crack fill's and the shadow tiles' classes, the stencil
  cut's words and its want, the VU record's class and measured device, the no-volume window and
  its break, the compaction's DXT, the skin check's default and v0.11.2 work, the VU set's kind and
  words, the tile-based limits and orders) on every identity, again on every logged GPU of
  `DEVICES.md` at each Vulkan version of the matrix's edges with the profile's run inputs, and with
  no device (whatever an earlier device left) on every backend; the renderer's three pure
  predicates against their copies; the platform's reads: `ico_memory_floor_driver` and the
  present fallback's three driver tests against their copies on every identity, then on every
  vendor, driver id and driver text the gate on every combination of vsync, mailbox, backend and
  `[dev] present_fallback`, FIFO from the start on every mode, build and vsync, the window's
  swapchain question and the Android build's stock driver hint as their call sites compose them
  (copies taken before the move), and the attempt ledger's four phrases, from the table and as the
  deciders write them (`attempt_ledger.c` linked in); every row in force somewhere, every override
  link deciding some identity, no unlinked conflict. The one change since the copies were taken:
  v0.11.8 took off the queue's high global priority (issues 215 and 123: the `qualcomm-android`
  row's second setting, the choice `QUEUE_PRIORITY_HIGH`, its fake and `rhi_qprio.c`). The copy
  of its rule stays; the test counts the identities it asked on (it fails on none, a matrix that
  missed the row) and fails on any choice whose name holds `PRIORITY`. Every other comparison is
  the one made against v0.11.7's rules, so a pass shows the table's only change is that choice.
- `rhi_device_table_docs`: the list below against the table.

## The list

<!-- device-table:begin -->
<!-- generated by rhi_device_table_test --docs; the ctest rhi_device_table_docs fails on any difference -->

### The choices

| Choice | Default (no row) | The attempt ledger's words where no row sets it |
| --- | --- | --- |
| `TILER` | no | - |
| `TILE_PHONE` | no | - |
| `PROFILE_CLASS` | by backend: desktop (Vulkan), d3d12, opengl (OpenGL ES too, where no tile-based vendor row sets it), d3d11 | - |
| `TILE_CLASS` | 2 on the desktop classes, else 0 | - |
| `DYNAMIC_STATE_OFF` | no | - |
| `MEMORY_BUDGET_OFF` | no | - |
| `PASS_OBJECTS` | none | not Qualcomm's own driver |
| `SUBPASS_CLASS` | other | - |
| `ATTACHMENT_READ_OFF` | no | - |
| `VU_FALLBACK_PLAIN` | extended | - |
| `CAREFUL_PIPELINES` | no | - |
| `VU_PREPASS_OFF` | no | - |
| `COMPUTE_RECORD_OFF` | no | - |
| `COMPILER_SERIAL` | no | - |
| `PIPE_ROBUST_ASK` | no | - |
| `FIFO_FROM_START` | no | - |
| `FALLBACK_ELIGIBLE` | yes | - |
| `FALLBACK_SWITCH` | other | - |
| `MEMORY_FLOOR_CLASS` | other | - |
| `TURNIP_NOTE` | no | - |
| `SKIN_CHECK_DEFAULT` | no | - |
| `SKIN_AS_BEFORE` | no | - |
| `BLUR_FOLD_OFF` | no | - |
| `TILE_COLUMNS` | no | - |
| `LAMPS_MS` | no | - |
| `LAMPS_FILLPASTE` | no | - |
| `LAMPS_AREA` | yes on tile class 2 off a tile-based phone | - |
| `FILL11_CLASS` | 1 on tile class 1, 2 on tile class 2 off a tile-based phone, else 0 | - |
| `SHADOW_TILE_CLASS` | TILE_CLASS | - |
| `STENCIL_CUT` | no | - |
| `VU_COMPUTE_CLASS` | none | not the PowerVR class under Vulkan |
| `NO_VOLUME_CLASS` | no | not the PowerVR or MoltenVK class under Vulkan |
| `NO_VOLUME_BREAK` | no | - |
| `COMPACTION_CLASS` | other | off by default: measured on the Mali-G52 only (and on the PowerVR D-Series DXT-48-1536's compute record) |
| `COMPACTION_DEFAULT` | the class's: RD_VU_COMPACT_ARM_DEFAULT on g52, RD_VU_COMPACT_DEFAULT on dxt, else no | - |
| `MSAA_MAX4` | no | - |
| `SCENE_CAP_4096` | no | - |
| `MSAA_BUDGET` | no | - |
| `SHOT_LATE` | no | - |
| `LATE_PASS_TILER` | no | - |
| `UBER_AUTO` | no | - |
| `FOG_ORDER_TILER` | no | - |
| `CULL_FRUSTUM` | no | - |
| `PRESENT_FREE` | no | - |
| `ONE_AT_A_TIME` | no | - |
| `NARROW_SCOPES` | no | - |
| `COMP_TWO_PASS` | no | - |
| `NATIVE_DRAW` | no | - |
| `PRESENT_SCENE` | no | - |
| `NATIVE_SHARE` | no | - |
| `FOG_EARLY` | no | - |
| `TURN_ALL` | no | - |
| `MBLUR_PASS` | no | - |
| `AURA_MOVE` | no | - |
| `MBLUR_LOCAL` | no | - |
| `NATIVE_VTXPOS` | no | - |
| `AA0_PAIRS` | no | - |
| `MBLUR_TWO_TAPS` | no | - |
| `AA0_QUADS` | no | - |
| `MBLUR_GATHER` | no | - |
| `AA0_FIXED` | no | - |
| `A1X_FORMS` | no | - |
| `FOG_EARLY_OFF` | no | - |
| `RO_STENCIL_OFF` | no | - |
| `REDUCE_WINDOW_OFF` | no | - |
| `CLEAR_DUE_OFF` | no | - |

### The rows (31, in table order)

#### `tile-vendors`

Matches Vulkan or OpenGL ES on a Qualcomm, Arm, Imagination, Samsung, Apple or Broadcom GPU: backend Vulkan, ?; vendor 0x5143, 0x13B5, 0x1010, 0x144D, 0x106B, 0x14E4.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `TILER` | yes | a tile-based GPU | - | v0.5.0 | commit a54e2f896 (the fog's copy on tile-based GPUs) | never: these vendors' GPUs are tile-based by design |

#### `android`

Matches Vulkan on Android: backend Vulkan; OS Android.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `TILER` | yes | a tile-based GPU (every Android GPU) | - | v0.5.2 | commit 6ba1c875a | never: a phone GPU missing from the vendor list would take the desktop defaults |
| `TILE_PHONE` | yes | a tile-based phone GPU: v0.11.2's wide barriers (where no row sets NARROW_SCOPES) and single submission wait, the loss rung | issues 179 and 211 | v0.11.4 | commit 6fb557768; the Mali-G52 and the Adreno 710 lost the device in the first 3D scene on v0.11.3 and not on v0.11.2 (v0114/evidence/179, v0114/evidence/211) | a phone log without a loss under v0.11.3's scopes and wait |
| `PRESENT_FREE` | yes | Frame rate Original: each picture's GPU work waited for before its present, outside the swapchain's lock, where the first presents show the driver's present waits for the GPU (decided at run time; the next picture recorded meanwhile, not skipped as busy) | issue 179 | v0.11.12 | the Mali-G52's v0.11.11 log: its present returned at the picture's GPU end, the swapchain's lock held through it, and 21 to 30 game frames a 10 s block were skipped as busy at 22.0 to 22.6 of 25 fps (v01112/evidence/179); the owner's Pixel (PowerVR, v01112/evidence/owner-rc5): 0.8 ms present calls, the wait added 9 to 13 ms a picture, so the rule takes each device's own verdict | an Android log whose verdict line reads wrong for its driver (on with presents that return early, off where they wait for the GPU) |

#### `ios`

Matches Vulkan on iOS through MoltenVK: backend Vulkan; OS iOS; MoltenVK yes.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `TILE_PHONE` | yes | a tile-based phone GPU: v0.11.2's wide barriers and single submission wait, the loss rung | issues 179 and 211 | v0.11.4 | commit 6fb557768 (Apple's phone GPUs taken with Android's) | an iOS log under v0.11.3's scopes and wait |

#### `tiler`

Matches a tile-based GPU: a tile-based GPU (TILER) yes.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `DYNAMIC_STATE_OFF` | yes | dynamic depth and blend state off by default | - | v0.7.10 | commit b6aed5556: a PowerVR phone's pictures shook between ticks with it on and were steady with it off | a tile-based phone steady between ticks with [dev] dynamic_state = true |
| `MSAA_MAX4` | yes | MSAA up to 4 samples (a memory limit on what Options offer) | - | v0.6.0 | commit aaf47d91d | a queried memory budget in place of the class |
| `SCENE_CAP_4096` | yes | the scene at most 4096 pixels a side (a memory limit: phones share memory with the system) | - | v0.5.1 | commit ab60630ce | a queried memory budget in place of the class |
| `MSAA_BUDGET` | yes | the MSAA scene's scale halved to its memory budget (a limit) | - | v0.6.0 | commit 522a08a16 (RD_MSAA_TILER_BUDGET) | a queried memory budget in place of the class |
| `SHOT_LATE` | yes | the state picture's late shot | issue 179 | v0.11.5 | commit 771a52f71 | a phone log whose state pictures cost nothing with the old path |
| `LATE_PASS_TILER` | yes | list 11's late pass (RD_LATE_DEFAULT) under Vulkan | - | v0.11.5 | commit 7a78f02b4 | a tile-based phone's pass times without it |
| `FOG_ORDER_TILER` | yes | the tile-based fog order | - | v0.5.2 | commit 336bc4e00 | never: a tile-based GPU's copy path first |
| `CULL_FRUSTUM` | yes | cull frustum by default | issue 179 | v0.11.2 | commit fa98a57ba: the occlusion test cost a phone's CPU more than it saved | a phone log where the occlusion test saves time |

#### `tile-phone`

Matches a tile-based phone GPU: a tile-based phone (TILE_PHONE) yes.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `MEMORY_BUDGET_OFF` | yes | VK_EXT_memory_budget not asked | - | v0.11.5 | commit 1859caa76 (a phone's free memory is the system's own measure) | never: Android's MemAvailable is the measure there |
| `SKIN_AS_BEFORE` | yes | the skin check issues v0.11.2's work, and none of its own pipelines (box check, twins, c2, column 3) is compiled | issues 211 and 217 | v0.11.4 | commit cf4256f8d; issue 217: of the Adreno 710's four runs on v0.11.8 and v0.11.9 the one that kept the device had none of them compiled, the three that compiled them lost it in the first 3D scene (v01110/evidence/217) | a phone log without a loss with the box checks and the twins drawn |

#### `intel-windows-1.3.215`

Matches Vulkan 1.3.215 or older on Intel's Windows driver: backend Vulkan; vendor 0x8086; driver: Intel's Windows driver (driver id 5, or id 0 on a Windows build); Vulkan 1.3.215 or older.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PASS_OBJECTS` | intel | render passes as VkRenderPass objects, the store passes on a colour target ("Intel's Windows driver at Vulkan 1.3.215 or older (the final drivers for 6th to 10th gen graphics crash in vkCmdBeginRendering)") | - | v0.11.3 | an HD 530 on 101.2125 crashed in vkCmdBeginRendering (v0113/evidence/igpu) | never: Intel ships no newer driver for 6th to 10th gen graphics |
| `SUBPASS_CLASS` | intel | the subpass read probed | - | v0.11.6 | commit 7a717025c (RHI_SUBPASS_PROBE_INTEL_DEFAULT) | never while the row holds the passes |

#### `qualcomm-android`

Matches Vulkan on Android, Qualcomm's own driver by its id: backend Vulkan; OS Android; driver: Qualcomm's own driver by its id (vendor 0x5143, driver id 8 or 0).

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PASS_OBJECTS` | qualcomm | render passes as VkRenderPass objects ("Qualcomm's own driver (issue 123: its GPU hangs inside a pass begun with vkCmdBeginRendering; VkRenderPass objects are the driver's oldest path, the same picture)") | issue 123 | v0.11.6 | the Adreno 740 (512.676) and Adreno 710 (512.800) hang inside a pass begun with vkCmdBeginRendering (v0117/evidence/123) | the reporter's next log: no hang inside a pass |

#### `qualcomm`

Matches Vulkan, Qualcomm's own driver by its id: backend Vulkan; driver: Qualcomm's own driver by its id (vendor 0x5143, driver id 8 or 0).

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `ATTACHMENT_READ_OFF` | yes | the rasterization-order attachment read not offered | issue 89 | v0.7.8 | an Adreno 830 on 512.800.72 drew wrong colours through it (commit 92347c556) | a Qualcomm driver that draws issue 89's frames right (no version known) |
| `SUBPASS_CLASS` | qcom | the subpass read off by default | issue 123 | v0.11.6 | commit 7a717025c | a probe on Qualcomm's driver without a loss |

#### `vendor-unknown`

Matches no vendor id (no device yet, or the D3D12 backend): vendor 0x0000.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `MEMORY_FLOOR_CLASS` | unknown | the free-memory floor's cautious rule (the driver not known) | issue 161 | v0.10.0 | commit f4b238e57 | never: no vendor id names no driver |
| `FALLBACK_ELIGIBLE` | no | the present fallback's switch not taken | issue 123 | v0.10.2 | commit d8624d3ba | never: no vendor id names no driver |

#### `qualcomm-text`

Matches Qualcomm's own driver by its text: driver: Qualcomm's own driver by its text (vendor 0x5143, driver id not 18, no Mesa or Turnip in the text).

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `MEMORY_FLOOR_CLASS` | qualcomm | the free-memory floor at 17 % up to 2048 MB, its stop kept to the next start | issue 161 | v0.10.0 | commit f4b238e57 (v096/evidence/161) | a Qualcomm driver log that starts without the system ending the app |
| `FALLBACK_SWITCH` | yes | the present fallback's switch to FIFO allowed | issue 123 | v0.10.2 | commit d8624d3ba; on a Mali-G52 the switch lengthened the blocks (issue 179) | a Qualcomm driver log whose mailbox presents do not block |

#### `qualcomm-text-android`

Matches Android, Qualcomm's own driver by its text: OS Android; driver: Qualcomm's own driver by its text (vendor 0x5143, driver id not 18, no Mesa or Turnip in the text).

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `FIFO_FROM_START` | yes | FIFO from the first swapchain with vsync off | issue 123 | v0.10.2 | commit fc627fcb2 | a Qualcomm driver log whose mailbox presents do not block |

#### `mesa-drivers`

Matches a Mesa driver (driver id 18, or Mesa or Turnip in the driver text): driver: a Mesa driver (driver id 18, or Mesa or Turnip in the text).

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `FALLBACK_ELIGIBLE` | no | the present fallback's switch not taken (a Mesa driver) | - | v0.10.2 | commit d8624d3ba | a Mesa driver log whose mailbox presents block |

#### `qualcomm-vendor`

Matches Vulkan, vendor 0x5143: backend Vulkan; vendor 0x5143.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PIPE_ROBUST_ASK` | yes | VK_EXT_pipeline_robustness asked for the skin check (with robust access on) | issue 163 | v0.10.4 | commit 68d97aa77 | the skin check's end |

#### `adreno`

Matches Vulkan, vendor 0x5143, not MoltenVK: backend Vulkan; vendor 0x5143; MoltenVK no; overrides other-tiler.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PROFILE_CLASS` | adreno_qualcomm | profile class Adreno, Qualcomm's driver | - | v0.7.10 | commit 85e9bc65e | never: a class |
| `SKIN_CHECK_DEFAULT` | yes | the skin check on with a window | issue 163 | v0.10.4 | commit 68d97aa77 | an Adreno log whose checks never fire |

#### `turnip-adreno`

Matches Vulkan, vendor 0x5143, not MoltenVK, Turnip: backend Vulkan; vendor 0x5143; driver: Turnip (driver id 18, or Turnip in the text; no vendor test); MoltenVK no; overrides adreno other-tiler.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PROFILE_CLASS` | adreno_turnip | profile class Adreno, Turnip | - | v0.9.7 | commit 712e015fa | never: a class |

#### `turnip`

Matches Turnip (driver id 18, or Turnip in the driver text): driver: Turnip (driver id 18, or Turnip in the text; no vendor test).

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `VU_FALLBACK_PLAIN` | turnip | the VU fallback's plain set ("Turnip driver, issue 163") | issue 163 | v0.9.7 | a skinned draw's vertex showed as a sliver through the extended set (v0105/evidence/123) | a Mesa version a device test shows free of the sliver with the extended set |

#### `adreno-740-qualcomm`

Matches Vulkan, Qualcomm's own driver by its id on device 0x43050A01: backend Vulkan; vendor 0x5143; device 0x43050A01 under mask 0xFFFFFFFF; driver: Qualcomm's own driver by its id (vendor 0x5143, driver id 8 or 0); overrides turnip.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `VU_FALLBACK_PLAIN` | table | the VU fallback's plain set ("Adreno 740, issue 107") | issue 107 | v0.7.8 | the whole device froze compiling v0.7.5 to v0.7.7's VU vertex shaders (driver 512.676.53, compiler E031.41.03.47; commit d3f88bd03) | a driver newer than 512.676 building the extended set |
| `CAREFUL_PIPELINES` | yes | the careful start-up set ("Adreno 740, issues 93 and 107") | issues 93 and 107 | v0.7.8 | both devices died inside the blind set's 2D half with v0.7.7 (commit 4dd2f86c7) | a driver newer than 512.676 making the start-up set in parallel |
| `VU_PREPASS_OFF` | yes | the VU pre-pass off ("Adreno 740 on Qualcomm's driver, issue 123") | issue 123 | v0.11.1 | the first scene's replays drew noise and submission 369 never finished (driver 512.676.1, compiler E031.41.03.64; commit 85adff65e) | a driver newer than 512.676 (compiler E031.41.03.64) running the pre-pass without a hang |

#### `adreno-640-qualcomm`

Matches Vulkan, Qualcomm's own driver by its id on device 0x06040001: backend Vulkan; vendor 0x5143; device 0x06040001 under mask 0xFFFFFFFF; driver: Qualcomm's own driver by its id (vendor 0x5143, driver id 8 or 0).

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `COMPILER_SERIAL` | yes | pipeline compiles one at a time, a 60 s pre-game limit ("Adreno 640 on Qualcomm's driver") | - | v0.12.0 | the owner's Pixel 4 XL (512.490): three device losses and three recovered GPU hangs, each at the first draws of pipelines made just before, those of rc50, rc57, rc58 and rc47 made on several threads at once; its cold-start checks drew wrong pixels through batch-made pipelines alone (v01117/handbacks/LOSS3.md, FIXCHK2.md); inferred, not proven | the Pixel's next ten starts without a hang, or a hang whose new pipelines were made alone (the stall's bound-pipelines line) |

#### `stock-qualcomm-android`

Matches Android, no driver package, vendor 0x5143: OS Android; vendor 0x5143; a driver package no.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `TURNIP_NOTE` | yes | the hang and loss boxes name a Turnip package | - | v0.9.5 | UI_STR_GPU_HANG_TURNIP | never: a hint, no renderer choice |

#### `arm`

Matches Vulkan, vendor 0x13B5: backend Vulkan; vendor 0x13B5.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `SUBPASS_CLASS` | arm | the subpass read off by default | issue 179 | v0.11.6 | commit 7a717025c | a probe on an Arm driver without a loss |

#### `arm-android`

Matches Vulkan on Android, vendor 0x13B5: backend Vulkan; OS Android; vendor 0x13B5.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `ONE_AT_A_TIME` | yes | one picture on the GPU at a time: each picture handed to the GPU once the one before has ended its GPU work, the ahead order held off (the next picture walked, acquired and recorded meanwhile) | issue 179 | v0.12.0 | the Mali-G52's logs alone: with two pictures queued (v0.11.5, 7, 10, 12, 14 and 15) single render passes stalled at 13 to 44 times their median and the pictures' mean GPU span was 87 to 90 ms against medians of 47 to 66; with one at a time (v0.11.13, v0.11.16's second start) they did not (a correlation, not a proven cause; v01117/handbacks/PERF.md). No log of another vendor or of a Mac shows it, so they keep v0.11.16's order | the Mali-G52's next log: the stall table and the hand-over clause (0 in N) with one at a time; another Arm GPU's log whose rate falls by the GPU's idle gap |

#### `mali`

Matches Vulkan, vendor 0x13B5, not MoltenVK: backend Vulkan; vendor 0x13B5; MoltenVK no; overrides other-tiler.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PROFILE_CLASS` | mali | profile class Mali | - | v0.7.10 | commit 85e9bc65e | never: a class |
| `BLUR_FOLD_OFF` | yes | the blur fold off (the G52 is bound by its ALU) | - | v0.9.4 | commit cab17538a | a Mali log where the fold saves time |
| `COMP_TWO_PASS` | yes | the shadow composites and levels by their own entry through the two-pass blend (sprite_comp_ps_nodual for both passes, on where its start-up self-test passes) | issue 179 | v0.12.0 | the Mali-G52's first room (v01116/evidence/179, L15:3930): list 3's pass 7.15 ms of 42.4, nine full-picture draws through sprite_ps_nodual (10030 SPIR-V words) where the composites' path is 1127; the same bytes by construction, the self-test on the device (v01117/handbacks/PIXPASS.md) | a Mali log with it on: list 3's ms and the composites' 10 s line |
| `NATIVE_DRAW` | yes | the native draw of the world meshes on by default (rd_native.c: held until its own start-up picture check passes and off for the run where it fails, held during the other start-up self-tests, off for a start after a lost one) | issue 179 | v0.12.0 | the owner's ruling (2026-11-28: a device default for Mali); rd_native_ab's gate and coverage on the Mali-G52 frames (v01117/handbacks/NATIVE.md); no device-table row reads the tests' vendor fake for it, so the host's Arm fakes keep it off | the owner's check on a Mali phone and its log: the start-up check's line and the 10 s native draw line |
| `NATIVE_SHARE` | yes | the native draw's shared vertices of the skinned and later-marked meshes (rd_native_share.c: index lists written once by the CPU at a mesh's first upload, held to the same bytes as each corner's own value by the native draw's start-up check and off for the run where they differ, off for a start after a lost one) | issue 179 | v0.12.0 | the same pixels by construction (a vertex's output in those forms depends on the vertex and its triangle's marks alone); no draw of fillers alone and every draw's smallest value a multiple of 4, asserted by rd_vu_share_native (v01117/handbacks/VTXSHARE.md); the real GPU's, as NATIVE_DRAW | a Mali log with it on: the start-up line, the 10 s native draw line's shared vertices part and the bench's candidate with them off |
| `MBLUR_LOCAL` | yes | the motion blur read from the open pass by its own entry (rd_mblur_local.c: fx_local_mblur_ps, held to fx_local_ps's bytes by its start-up check and off for the run where they differ; a Mali without the local read makes nothing of it) | issue 253 | v0.12.8 | a Mali-G31 with the local read drew every motion blur by the general fx_local_ps, 8569 SPIR-V words where the entry has 5429, the same statements with the flags the motion blur never sets held as constants; the unit was off in releases for want of a ruling, not for a fault (docs/port/RENDER_PERF.md) | a Mali log with the local read: the 10 s mblur local line and the check's |

#### `mali-held`

Matches Vulkan, vendor 0x13B5, not MoltenVK (the units held back): backend Vulkan; vendor 0x13B5; MoltenVK no.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `FOG_EARLY_OFF` | yes | fog early off, and the fog's depth read in place that rides it (SCENE's depth copied at the fog and the fog drawn in a pass of its own, as before) | issue 179 | v0.12.1 | a guess, no Mali log with it on: it moves SCENE's depth copy and the fog into other passes at the first 3D scene and adds a start-up self-test's replays, the two places the Mali-G52 lost the device (docs/port/ANDROID_DIAGNOSTICS.md, docs/port/evidence/android/ROOT179.md); its gain measured on the Pixel 4 XL alone | a Mali log from a release candidate with it on: no loss, its 10 s line, list 4's ms |
| `RO_STENCIL_OFF` | yes | a read-only pass's stencil loaded as before (neither LOAD_OP_NONE nor the layout DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL with a DONT_CARE stencil load) | issue 179 | v0.12.1 | a guess, no Mali log with it on: a new attachment form on the depth the fog samples, the layout form relying on the driver not touching the depth for a DONT_CARE stencil load (without separateDepthStencilAttachmentAccess the specification allows it); the pass it acts on in a release rides fog early, held back here too; priced inside noise on the Pixel | a Mali log with fog early on and no loss, then one with this on |
| `REDUCE_WINDOW_OFF` | yes | the reduction drawn into DISPLAY, then the present, as before (not into the window's image in the present's pass) | issue 179 | v0.12.1 | a guess, no Mali log with it on: a new shader on the swapchain's image under the pre-rotation with no start-up self-test of its own, and the Mali-G52's presents are the path whose changes it felt (blocked presents, the FIFO switch lengthening them: docs/port/ANDROID_DIAGNOSTICS.md); 0.6 ms measured on the Pixel 4 XL alone | a Mali log from a release candidate with it on: no loss and its window line |
| `CLEAR_DUE_OFF` | yes | AURA_WORK's lazy clear drawn at the replay's start as before (its clear-only pass kept) | issue 179 | v0.12.1 | a guess, no Mali log with it on: it removes a pass on a tile-based GPU, and the clear skip of the same family drew wrong textures or geometry on the owner's PowerVR phone, cause not found; the clear-only pass priced inside noise on the Pixel 4 XL | a Mali log from a release candidate with it on: no loss, the aura's pictures right |

#### `mali-g52`

Matches vendor 0x13B5, not MoltenVK, a device name with "Mali-G52": vendor 0x13B5; device name holds "Mali-G52"; MoltenVK no.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `COMPACTION_CLASS` | g52 | the index compaction's Mali-G52 class | issue 179 | v0.11.6 | commit 67dedc5d5 | never: a class |
| `COMPACTION_DEFAULT` | no | the index compaction off by default ("off by default on the Mali-G52: it blacked out the picture there in v0.11.6 and lost the graphics device in v0.11.16 (issue 179; RD_VU_COMPACT_ARM_DEFAULT 0)") | issue 179 | v0.12.0 | the moto g24 power's v0.11.6 pictures black from the first 3D picture on (v0117/evidence/179), its v0.11.16 start lost in the first self-test replay after the compaction's own test (v01117/evidence/179) | the cause found on a Mali-G52 the project can run |

#### `powervr`

Matches Vulkan, vendor 0x1010, not MoltenVK: backend Vulkan; vendor 0x1010; MoltenVK no; overrides other-tiler.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PROFILE_CLASS` | powervr | profile class PowerVR | - | v0.7.10 | commit 85e9bc65e | never: a class |
| `TILE_CLASS` | 1 | tile class 1 (the shadow tiles' and fill11's PowerVR class) | - | v0.11.5 | commit 71578e502 | never: a class |
| `LAMPS_MS` | yes | the lamps' 4-sample pass's class (RD_LAMPS_MS_DEFAULT decides) | - | v0.11.5 | commit f02f7b75a (the form the owner accepted on the PowerVR phone) | another class measured with it |
| `LAMPS_FILLPASTE` | yes | the crack fill in the paste's pass's class (RD_LAMPS_FILLPASTE_DEFAULT decides) | - | v0.11.5 | commit 7c69c3735 | another class measured with it |
| `LAMPS_AREA` | yes | the lamps' area's class | - | v0.11.5 | commit 653ad33bb | another class measured with it |
| `STENCIL_CUT` | yes | stencil outside the shadow window cut where its self-test passes | - | v0.11.5 | commit e6409f79b | another class measured with it |
| `VU_COMPUTE_CLASS` | class | the VU record by compute's class (off by default but on the measured device) | - | v0.11.6 | commit 2aea87a7b | a B-Series or Rogue log with it on |
| `NO_VOLUME_CLASS` | yes | the no-volume window's class (RD_NO_VOLUME_DEFAULT decides) | - | v0.11.6 | commit f575b4d3a | the window measured on the class |

#### `powervr-android`

Matches Vulkan on Android, vendor 0x1010: backend Vulkan; OS Android; vendor 0x1010.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `NARROW_SCOPES` | yes | v0.11.3's narrow barrier scopes: each buffer barrier names only the stages that can touch the buffer, so a picture's uploads and VU pre-pass may run beside the picture before's fragment work (ordering only: the same picture); the uploads of textures and the fog's table after the pre-pass; after a lost start the wide scopes again | - | v0.12.0 | the owner's Pixel 10 Pro Fold (PowerVR D-Series DXT-48-1536) on v0.11.17-rc8 in the boat scene: bound by its GPU at 19.4 of 19.6 ms a picture, the VU pre-pass 3.29 ms and the uploads 0.53 ms held behind the picture before's fragment work by 2.99 barriers a picture (v01117/review/BOATPERF.md); the losses under these scopes were a Mali-G52 and an Adreno 710 (v0114/evidence/179, v0114/evidence/211), no PowerVR log under them; the gain is unmeasured | the Pixel's next log: the VU pre-pass's compute-stage line (the record of K of M replays ended before the one before ended) and the GPU span; a PowerVR that loses the device |

#### `powervr-b-series`

Matches Vulkan, vendor 0x1010, "b-series" in the driver text: backend Vulkan; vendor 0x1010; driver text holds "b-series" (any case).

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `COMPILER_SERIAL` | yes | pipeline compiles one at a time, a 60 s pre-game limit ("PowerVR B-Series") | issue 188 | v0.10.2 | Imagination: the B-Series compiler is not thread-safe (BXM-8-256, 1.15@6133110; commit aad38ac8c) | a B-Series driver Imagination says is thread-safe |

#### `powervr-dxt-48-1536`

Matches Vulkan, vendor 0x1010, not MoltenVK, a device name with "PowerVR D-Series DXT-48-1536": backend Vulkan; vendor 0x1010; device name holds "PowerVR D-Series DXT-48-1536"; MoltenVK no; overrides powervr.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `VU_COMPUTE_CLASS` | measured | the VU record by compute (RD_VU_COMPUTE_CLASS_DEFAULT decides) | - | v0.11.6 | the fastest opening measured on the owner's Pixel 10 Pro Fold (commit 2aea87a7b) | never: measured |
| `NO_VOLUME_BREAK` | yes | the no-volume break mode's device | - | v0.11.6 | commit f575b4d3a | never: measured |
| `COMPACTION_CLASS` | dxt | the index compaction's DXT class | - | v0.11.6 | commit 67dedc5d5 | never: a class |
| `COMPACTION_DEFAULT` | yes | the index compaction's default (RD_VU_COMPACT_DEFAULT; on where its self-test passes) | - | v0.11.6 | commit 67dedc5d5 | never: measured |

#### `moltenvk`

Matches Vulkan through MoltenVK: backend Vulkan; MoltenVK yes; overrides other-tiler.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PROFILE_CLASS` | apple | profile class Apple | - | v0.7.10 | commit 85e9bc65e | never: a class |
| `NO_VOLUME_CLASS` | yes | the no-volume window's class (RD_NO_VOLUME_DEFAULT decides) | - | v0.11.6 | commit f575b4d3a | the window measured on a Mac or an iPhone |

#### `other-tiler`

Matches Vulkan or OpenGL ES, a tile-based GPU of no class row: backend Vulkan, ?; a tile-based GPU (TILER) yes.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `PROFILE_CLASS` | tiler | profile class another tile-based GPU | - | v0.7.10 | commit 85e9bc65e | never: a class |

#### `tile-classes`

Matches a tile-based profile class: profile class adreno_qualcomm, adreno_turnip, mali, powervr, apple, tiler.

| Choice | Value | What | Issue | Since | Evidence | Revisit |
| --- | --- | --- | --- | --- | --- | --- |
| `TILE_COLUMNS` | yes | the tile-based columns: glow fold off, uint views off, local reads where offered, aura box, the aura paste's band through a copy where there is no local read, pass area, pass cut, shadow merge, menu text baked at scale 2 | - | v0.7.10 | commits 85e9bc65e, 5c97fa012 and the v0.10.0 to v0.10.1 profile rows; the aura paste's band: the Mali-G52's whole paste 3.86 ms of 42.4 a picture (issue 179, v01116/evidence/179) | each column on a measurement of its own |

<!-- device-table:end -->
