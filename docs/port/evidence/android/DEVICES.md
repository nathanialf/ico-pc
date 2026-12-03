> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

I found 23 distinct GPU/driver combinations in the evidence logs, plus several issues without logs. Nothing was modified, built or run. Every "Log" path below is relative to `scratch/`, except M1's, which is in full. `:N` is a line number in that row's log.

## 1. Devices (newest log for each)

| ID | Device / GPU | Driver, Vulkan | OS | Issue(s) | Newest | Log |
|---|---|---|---|---|---|---|
| M1 | moto g24 power, Mali-G52 MC2 | r32p1 (32.1.0), 1.1.177 | Android 14 | 179, 164, 173 | v0.11.5 | `/tmp/claude-1005/-primary-dev-ico-pc/81673724-4ae3-41d9-84b5-ed34783cdb04/scratchpad/i179-v0115/ico-pc.log` |
| M2 | Galaxy A12, Mali-G52 (13b5:72120000) | r38p1, 1.3.213 | Android | 95 | v0.7.8 | `evidence-v079/95/log4-v078.log` (also `issue-drafts/issue-95/ico-pc.log`) |
| Q1 | Adreno 740 tablet (3048x2032, 120 Hz) | Qualcomm 512.676, 1.3.128 | Android | 123, 128, 107, 93, 193, 144 | v0.11.4 | `v0115/evidence/123/ico-pc.log` |
| Q2 | Adreno 740 console | Qualcomm, 1.3.128 | Android | 161 | v0.9.5 | `v096/evidence/161/ico-pc.log` |
| Q3 | Galaxy A36, Adreno 710 | Qualcomm 512.800.80, 1.3.284 | Android | 211, 129, 138, 184 | v0.11.3 | `v0114/evidence/211/report/ico-pc.log` |
| Q4 | Adreno 810 | Qualcomm, 1.3.284 | Android | 177 | v0.9.6 | `v098/evidence/177/ico-pc.log` |
| T1 | Adreno 740 | Turnip Mesa 26.3-devel, 1.4.363 | Android | 163, 123 | v0.10.4 | `v0105/evidence/123/zip/ico-pc.log` |
| T2 | Retroid Pocket 6, Adreno 740 | PurpleVK (a Turnip build), 1.4.359 | Android 13 | 209 | v0.11.2 | `v0113/evidence/209/ico-pc.log` |
| Q5 | Adreno 505 | 1.0.61 (refused at start) | Android 8 | 158 | v0.9.6 | `v097/evidence/158/ico-pc-v096-android8.log` |
| P1 | Moto G54, PowerVR BXM-8-256 | B-Series 1.15, 1.1.170 | Android | 188, 204 | v0.11.0 | `v0111/evidence/204/ico-pc-v0110.log` |
| P2 | Pixel 10 Pro Fold, PowerVR DXT-48-1536 (maintainer's rc phone) | D-Series 26.1, 1.4.344 | Android 17 | rc | v0.11.5-rc34 | `v0115/evidence/rc34/ico-pc.log` |
| I1 | Intel HD 530 | 101.2125, 1.3.215 | Windows | posted on 123 | v0.11.1 | `v0113/evidence/igpu/zip/ico-pc.log` |
| N1 | GTX 1660 (+ UHD 630) | 617.14 | Windows | 203 | v0.11.1 | `v0112/evidence/203/trans/ico-pc.log` |
| N2 | GTX 750 Ti | D3D11 FL 11_0 / GL 4.3 / VK 581.80 | Windows | 126, 103 | v0.9.7 | `v098/evidence/126b/out/v15344/ico-pc.log` |
| N3 | GTX 1070 Ti (Pascal) | 581.80 | Windows | 92 | v0.7.5 | `issue-drafts/issue-92/log2/ico-pc.log` |
| N4 | GTX 1650 | 617.42 | Windows | 90 | v0.7.5 | `issue-drafts/issue-90/logs2/v075-fixed.log` |
| N5 | RTX 4060 Laptop (+ 780M) | 610.74 | Windows | 182, 174 | v0.10.0 | `v0101/evidence/182/ico-pc.log` |
| N6 | RTX 3050 / RTX 2000 Ada / RTX 4090 / RTX 3090 | 577–617 | Windows | 142 / 106 / 130, 120 / maintainer | v0.8.6–v0.11.1 | `v091/evidence/142/report-20261025-124910.hm/ico-pc.log`, `v090/evidence/106/frame-20261024-094512-v13782/ico-pc.log`, `v094/evidence/130/ico-pc.log`, `v0111/evidence/icon/ico-pc-v0111-rc1.log` |
| A1 | RX 7700/7800 XT | RADV Mesa 25.3 / 26.2.5 | Linux | 146, 147 | v0.9.0 | `v091/evidence/146/frame-20261025-221358-v2567/ico-pc.log`, `v091/evidence/147/ico-pc.log` |
| A2 | Ryzen Z1 Extreme | RADV 26.2.4 | Linux | 151 | v0.9.1 | `v092/evidence/151/report/ico-pc.log` |
| A3 | RX 9060 XT | AMD LLPC 26.9.2 | Windows | 159 | v0.9.3 | `issue-159/dump/ico-pc.log` |
| X1 | Apple M2 Pro | MoltenVK 1.4.2 | macOS | 102 | v0.7.7 | `v090/evidence/102/dump/ico-pc.log` |

No Xclipse, Immortalis or Mali-G31 device has ever sent a log.

## 2. Capabilities (from the logs)

| ID | dualSrc | Destination read (interlock / raster-order / local) | Record path | Barriers / wait | Dynamic state | VU pre-pass | Robust | Heap |
|---|---|---|---|---|---|---|---|---|
| M1 | **no → two-pass** :35,:84 | no/no/no :38; subpass read off :39 | **no vertex stores → compute record** :36,:45,:120 | wide / single :30-31 | no :42 | on :69 | on, unmarked key :9,:41 | 3772 MB :32 |
| M2 | **no** :15 | no/no | – | – | – | – | – | – |
| Q1 | yes | no/no/**no** :61 | vertex stores yes :67 | wide / single :54-55 | no :64 | **off (device table)** :87 | on, robustness2 :63 | 11453 :56 |
| Q3 | yes | no/no/yes :34 | yes :40 | – | no :37 | on :57 | on, set by the game after 2 lost starts :17 | 5345 :29 |
| T1 | yes | no/**yes**/yes :39; blend exact :64 | – | – | no | off :62; plain set :56 | on :41 | 8590 |
| T2 | yes | no/yes/yes :30 | yes :36 | – | no | on :55 | off :32 | 8448 |
| P1 | **no** :27 | no/no/no :29 | pre-pass self-test **failed**, so off :112 | – | no :32 | off | off :31 | 7612 |
| P2 | yes | no/no/yes :36 | yes :42 | wide / single :29-30 | no :39 | on :65 | off | 15552 |
| I1 | yes | **interlock yes**/no/no :54 | – | – | depth yes, blend no :57 | on :79 | off | 8129 |
| N1, A1–A3 | yes | interlock yes / local yes | – | – | yes (EDS3) | on | off | – |
| N2 (D3D11) | yes | n/a; fixed-function :40,:43 | – | – | – | – | D3D11's own | – |
| X1 | – | interlock yes :191; blend exact :206 | – | – | – | – | – | – |

All of M1, Q1, Q3, T1, T2, P1 and P2 have D32F depth. Q5 lacked D32F at v0.9.6 (`v097/evidence/158/ico-pc-v096-android8.log`). Timestamps: M1 has them (64 bits, :46), Q1 has them (48 bits, :68), **P1 has none** (`v0111/evidence/204/ico-pc-v0110.log:58`).

## 3. Performance (heaviest blocks)

| ID | Block | fps | GPU ms / % busy | Bound by | Top two classes |
|---|---|---|---|---|---|
| M1 | 24a4demo cutscene :1389 | 8.2 of 25 | 118.8 / 97 % | GPU | list 0 (incl. before) 81.05, aura 8.93 (:1390) |
| M1 | stage 3 play :2431 | 16.5 | 55.0 / 91 % | GPU | list 0 27.97 ms; list 3 is about 9.5 in the comparable block :2588 |
| Q1 | :1730 / :1579 | 27.9 / 30.2 of 120 | 34.3 / 31.6, about 96 % | GPU | glow 7.90, list 0 7.14 (:1731) |
| P2 | title :907 | 43.5 | 22.7 / 99 % | GPU | – |
| T1 | :938 | 31.1 | 32.3 span | – | – |
| T2 | :1454 | 18.9 | 11.9 span | not GPU (inference) | – |
| P1 | :904 | 16.9 (game 29.7) | no timestamps | unknown; long slot waits :856 | – |
| I1 | :572 | 58.9 | 11.6 | – | – |
| N2 | :660 | 43.4 | 8.7 | CPU / render thread (`v0101/evidence/126/analysis.md`) | – |
| Q4 | :312 | 29.9 | 25.6 | – | – |
| M2 | (draft) | about 1 | 400–630 ms a picture | GPU | `issue-drafts/issue-95-v079.md` |

M1 also had present calls that blocked for 254–385 ms in `vkQueuePresentKHR`, but only in the cutscene blocks (:1265, :1334, :1401). Q1 has stalls of the same shape at 337–371 ms (`v0115/design/ADRENO123.md:27-29`).

## 4. Known defects (from the drafts and design docs)

- **Adreno 740, Qualcomm driver (123):** the GPU hangs inside list 0 and recovers in about 350 ms, only in stage 12. The VU pre-pass is off by the device table. v0.11.5 adds logging only (it names the hung draw). Still **open**: the reporter's comment of 11-11 says freezes every 10 s on v0.11.4.
- **Adreno 710 (211):** the device was lost after hangs at "piece 4 of 39, list 0" with memory below the floor (882 against 908 MB). Same mechanism as 123 (inference in ADRENO123). Closed, but no clean log since.
- **Mali-G52 MC2 (179):** the v0.11.3 device loss put v0.11.4 on the fallback ("loss ladder") step with the pre-pass off. v0.11.5 runs the defaults and the reporter says "cinematics improved a little". **Open.**
- **Intel HD 530:** `vkCmdBeginRendering` crash on a live switch to 2x. Fixed in v0.11.3 with classic render passes (release notes). Not verified on the device.
- **Pascal (92):** loops in the VU shaders crashed the driver. Fixed with loop-free shaders (v0.7.7); closed.
- **RADV dual-source (146, 154):** the dual-source blend state was not cleared between draws. Fixed in v0.9.3; closed.
- **Turnip (163):** uses the plain VU set; the skin check came in v0.10.5. Not verified on the device.
- **PurpleVK MSAA shadow (209):** fixed in v0.11.3. Not verified on the device.
- **Vulkan 1.0 / Adreno 505 (158):** D24S8 fallback in v0.9.7. No log since.
- **Adreno 618, Vulkan 1.1 (145):** no log ever sent.
- **D3D11 on GTX 750 Ti (126):** an earlier shader compile error is gone by v0.9.7; the remaining drops come from the render-thread bake and CPU. Closed.
- **PowerVR BXM:** first-start hang fixed in v0.10.2 (188). The record self-test fails, so the pre-pass is off (204). Unverified.

## 5. Patterns across devices

From the logs:
- **No dualSrcBlend:** only on Arm Mali (M1, M2) and PowerVR B-Series (P1). Every Adreno, the PowerVR D-Series and every desktop GPU has it.
- **DATE snapshot (copy and pass break) instead of an in-pass read:** M1, Q1, P1 and every Windows/AMD desktop.
- **Wide barriers and a single submission wait:** the default on every tile-based phone (M1, Q1, P2).
- **No vertex stores:** only on M1, which takes the compute record path.
- **GPU-bound:** M1, Q1, P2, M2. **Not GPU-bound:** T2, N2, and likely P1 (no timestamps, so this is inference).
- **Short of memory:** M1 (497 MB lowest available; start-up set limited at :167), Q1 (start-up set stopped at :299-302), Q3 (below the floor at the loss), Q2 (161's draft says memory critically low).

Inference: list 0 (the VU geometry pass) is the largest cost on every weak device. On M1 it scales with draws and triangles, up to 81 of 119 ms. The blend fallbacks are probably secondary, but there is no counter to show it.

## 6. What the logs could not tell

- GPU frequency: not readable on M1 (:21) or Q1 (:48).
- GPU time by pipeline: "not measured" (M1 :1392 area).
- On a tile-based GPU, "before list 0" and list 0 come out as one figure.
- The vertex fit has no spread (R² 0.07), so no per-device rates.
- There is no count of draws that took the two-pass blend; only "0 exact blends" is printed.
- There is no count of pass breaks by reason (DATE, fog copy, aura, resolve), and no count of DATE retakes split by inside or outside the area.
- M1 printed exactly 81.05 ms in two different blocks (:1323 and :1390); this needs checking.

Counters to add for the next log:
1. Two-pass blend draws and their pixels, per block.
2. Pass breaks by reason, with bytes.
3. Per-list sum of screen-box area next to triangles, to separate fragment from vertex cost.
4. Per-pipeline-class GPU time from one sampled replay.
5. DATE snapshots retaken, and why.
6. Present-block causes (the compositor, the acquire).
7. Minimum available memory per block against the floor.

## 7. GitHub issues not covered by the evidence

- #124: severe glitches on Adreno 740 (v0.7.9).
- #117 and #93: Odin 2 Portal slower than v0.5.2.
- #121, #49 and #89: Steam Deck (GPU 90–99 %, 35 fps). No VANGOGH log is in the evidence.
- #109: Galaxy S25+ (SD 8 Elite), invisible menus.
- #115: Mac blockiness.
- #200: RTX 3070 Ti, blending around text (v0.10.5).
- #201: Mali-G31 handhelds asking for GL ES (open).
- #51 and #87: Android/PC performance with no device named.
- #32: "could not start game graphics" (screenshot only).
- #168: platform-support thread (open).