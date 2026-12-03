> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# Issue 126, v0.10.0 playthrough: the 30 fps episodes

Reporter: GTX 750 Ti, Windows, Direct3D 11, Custom 2x 16:9, Frame rate 60, vsync on, fullscreen. This is the vsync lock (`ico-pc.log:25` "the cap equals the refresh", `:118`, `:174`). No texture pack is loaded (`:128`). The language is pt-br, a community translation whose subtitles are drawn as text (`:14`, `:1329`). The render thread is on, D3D11, with no submit thread (`:122`, `:124`). Nothing was built or changed. The replays ran on lavapipe.

Files: `episodes.txt` (one row for each 10 s block with a drop, with its log lines) and `episodes.py` (the parser that made it: `python3 -I episodes.py ico-pc.log`).

## 1. The numbers

- 1081 ten-second blocks, 942 of them at 60.0 presented fps. There are 132 drops in 106 blocks and 7847 presents refused: about 260 s at 30 out of about 3 h (2.4 %), one drop every 82 s on average.
- Every drop is the lock's step rule (`port/platform/pace_policy.c:1010-1061`). A step that ends half a period late arms it. A second late step within 60 steps drops to 0 in-between presents a step (30 a second), held for 60 steps. A probe follows after `PACE_PROBE_WAIT` = 120 steps on time (`pace_policy.h:186-190`). So each drop is 2 s at 30, then back to 60: his "drops to 30 for a few seconds then returns".
- Eight drops are written out in full (`:767`, `:818`, `:842`, `:872`, `:1100`, `:1589`, `:2133`, `:42170`). Six of them read "1 steps after one ... late": one stall longer than a period made two late steps in a row, so a single hitch confirms its own drop. The rule's intent, "a drop needs lateness that lasts" (`pace_policy.h:99-110`), does not hold for a stall of 25 ms or more.
- In the drop windows: 0 pipelines created in every slow replay and slow step, and disc waits of 0 except one of 18 ms (`:4727`).

## 2. The episodes by cause

The class is taken from the longest slow replay or slow step in the block (the rules are in `episodes.py`). The text bake is inferred, because the log has no bake timer. The reasoning: the game's own textures cost 0.40 ms of upload a replay on average (`:728`). A replay with 1-5 textures, an upload part of 10 ms or more and 4-18 MB uploaded is therefore a 2x sheet page (2048 x 1024 RGBA8 with its apron, about 8.5 MB, `port/ui/menu_font.c:44-56`).

| Class | Blocks | Drops | Refused | Example (log line) | Where from |
|---|---|---|---|---|---|
| Menu and subtitle text baked at 2x | 47 | 65 | 3958 | `:770` 39.6 ms replay, upload 27.1; `:845` 88.1 ms, upload 74.7; `:6146`-`:6152` 48.6 / 71.1 / 89.5 ms after the pause; `:50192` 69.6 ms, upload 58.5, in a cutscene | new in v0.10.0 (sect. 3) |
| Stage entry: 52-99 texture decodes on the game thread (39-82 ms steps) and their uploads | 19 | 19 | 947 | `:1082` step 38.9 ms, 84 decodes; `:1577` 42.9 ms, 87; `:22646` 71.9 ms, 99 | as in v0.9.7 |
| Render-thread CPU blips (interp 8-9, walk 8, acquire 8-14 ms) | 17 | 22 | 1160 | `:18795` 24.8 ms replay, interp 8.1; `:27892` 23.4 ms, interp 8.0 | new (render thread) |
| D3D11 submit or present 18-73 ms | 12 | 13 | 874 | `:17902` submit 29; `:19597` submit 32; `:27948` present 72 (the F12 dump's) | unknown, the driver |
| Mesh uploads and upload-ring growth at a room's first frames | 6 | 7 | 433 | `:35353` 63 ms, 372 meshes; `:18705` ring to 128 MB | as in v0.9.7 |
| GPU picture over 16.7 ms | 5 | 6 | 475 | `:2160` GPU 17.0 (the capsule escape); `:51596` GPU 23.0 | as in v0.9.7 |

Where the text bakes fall, by nearest earlier event: a cutscene starting (`menu screen 54 -> 55`, play to scene, `port/core/region_pal.c:66-67`): 16; the port's Settings pages (80 and up): 11; the pause (57, or the pause picture's `state:` line): 11; achievement popups: 2; subtitle lines: 2; other: 5. In play, that means cutscenes and popups. The pt-br subtitles change line every few seconds; one cutscene at `:50127`-`:50395` has eight stalls in about a minute. This is his "random moments in rooms".

The capsule fall (stage 45, from `:1578`) has two drops: the entry (`:1577`, 87 decodes, like v0.9.7's lines 606-613) and the escape (`:2133`: 22.4 ms then 21.4 ms late, GPU span 16.7 ms; `:2160` GPU 17.0), the same GPU-bound picture v0.9.7 had (`v098/handbacks/DUMPS.md`, the 126 section: GPU span 17.2 ms).

## 3. What v0.10.0 changed on his path

1. **The 2x text bake (commit 3f2bf521e: in v0.10.0, not in v0.9.7).** At 2x, a menu-text page now keeps finished RGBA8 texels on the device (`port/render/rd_tex.c:1132-1146`: `rd__sheet_bake_scale` is true for 2). It was meant for the phones' menus. The bake runs in the upload phase on the render thread (`port/render/rd_upload.c:504-570`, `rd__sheet_bake_texels` writing into the ring), over the dirty rectangle grown by the rims (`rd__sheet_bake_grow`). In v0.9.7 a 2x page uploaded its R8 coverage by memcpy and the sheet shader drew it. v0.9.7's log of the same title menus (`v098/evidence/126b/out/v15344/ico-pc.log`) has 14 menu-screen changes and no upload part over 23.7 ms. v0.10.0's log has 294 slow replays with an upload of 10 ms or more, 119 of them 25 ms or more.
2. **The render thread on D3D11** (`:124`; "untested on hardware" until now). The game thread's calls that change the renderer wait for the picture's reads (`port/render/rd_thread.c:500-528`, `rd__texlock_wait`). The reads run from the interpolation to the end of the walk (`rd_thread.c:234-252`, `port/render/rd_submit.c:96-100`). With no submit thread, the reads include the D3D11 acquire, which is the frame-latency wait for the display (`port/rhi/d3d11/d3d11_swapchain.c:240-249`, `port/render/rd_present.c:552-557`). They also include the uploads, and so the bake. The game thread waits through both as read waits. The step rule does not excuse those: the display's excuse needs the wait passed in as the present's own (`pace_policy.c:1003-1004`). At the escape there were 301 read waits in 10 s, 4238.7 ms in total, about 14 ms each, begun during the interpolation (`:2108`). The replay at the same time spends interp 1.08 + acquire 10.05 + walk 2.73 ms (`:2111`). The game step went from 1.1-1.7 ms at stage 45 in v0.9.7 to an 8.5 ms mean, max 18.9 (`:2108`, `:2111`). Over the whole session the game thread waits about 1 s of every 10 s for the render thread (mean 976 ms a block). This is the risk the v0.10.0 draft named (`issue-drafts/issue-126-v0100-pacing.md`, owner note). It is now measured.
3. **CPU room.** The render thread spends 12.6 ms a picture on average and is under 10 % idle in 334 blocks. The CPU has 4 hardware threads (`:57`), shared with the game thread, 2 texture-decode workers, audio and the driver. The 8-9 ms interp/walk blips fit that contention, but nothing in the log proves it.
4. **Not implicated:** READWAIT's slot ahead works (every block says "0 pictures waited for their slot inside their reads"); the pre-pass compute copy (the VU pre-pass is 1.1-1.9 ms of GPU, `:18748`); pipeline creation (none).

So v0.9.7 "felt more stable" in those places for two reasons: the cutscene and menu text cost only a memcpy, and the wait for the display was the present's own wait, excused when under a refresh late, not a read wait inside the game's step.

## 4. The two F12 frames (lavapipe, `--enhanced --resolution 2x --aspect 16:9 --stats --pass-times`)

| | z1 v212017 (stage 17) | z2 v318159 (stage 22) |
|---|---|---|
| Draws / passes a replay | 527 / 47 (lists 10, glow 18, aura 6, fog 2, reduction 2, crack fill 1, pre-pass 2, DATE 3) | 697 / 49 (lists 13, glow 18, aura 6, fog 2, ...) |
| VU draws | 968 in 348 GPU draws, 303 pairs fused | 754 in 537 GPU draws |
| Frustum cull | 100 of 436 scene draws | 89 of 708 |
| Lavapipe GPU split | of 694 ms: glow 178 (26 %), list 3 shadow + DATE 138 (20 %), aura 92 (13 %), pre-pass 82 (12 %), list 0 73, fog 47 | of 713 ms: glow 182 (26 %), list 4 139 (its 344x256 block; fog 70), list 3 131, pre-pass 78, aura 62, list 0 60 |
| His GPU, the block before | 11.82 ms (max 15.28): glow 2.41, list 0 1.89, pre-pass 1.87, list 3 1.82, aura 1.43 (`:18747-18748`) | 8.64 ms (max 12.34): glow 1.89, list 3 1.40, list 0 1.29, pre-pass 1.10 (`:27849-27850`) |
| The drops before the F12 | `:18687` text bake; `:18743` ring to 128 MB (`:18705`); `:18797` interp 8.1 | `:27894` interp 8.0, then the F12 |

The heavy parts are the glow chain (18 passes, two of them over the full 1376 x 896 scene), list 3's three DATE snapshots and the aura's six passes. But on his card both rooms average 8.6-11.8 ms, well under 16.7, so these drops are not the GPU. The F12 itself stalls 1.3-1.4 s (`:18849`, `:27941`) and causes the blocks at `:18858` and `:27949`.

## 5. Fixes

| Fix | Covers | Fits |
|---|---|---|
| A. Bake at 1x only on immediate-mode (desktop) profiles: `rd__sheet_bake_scale(2)` false there, as v0.9.7 drew 2x. The commit's own rd_pixel test drew the 2x frame through both shaders byte for byte, so the picture is unchanged. Today `[dev] sheet_shader = true` does the same (and also sends 1x through the shader). | 47 blocks, 65 drops, about half the time at 30 | v0.10.1 (FIX-BAKE) |
| B. On D3D11 and OpenGL without the submit thread, take the acquire (the frame-latency wait) outside the reads, at the end of the picture before, as READWAIT does for the frame slot. Or default `render_thread` off on D3D11 until a hardware log shows it gains. Either way it needs a pace_loop cell for a FIFO wait off the game thread (PACEEVAL finding 3). | the escape's 14 ms read waits, the acquire blips | later |
| C. Step rule: one stall longer than a period gives two late steps. Count back-to-back late steps as one hitch, or excuse known one-offs (texture decodes, ring growth) the way the disc wait is excused. A pacing-rule change for the user, with rate tests per picture time. | stage entries, ring growth, D3D11 spikes, CPU blips: about 60 drops | later |
| D. GPU work at the escape (the 750 Ti's own 17 ms pictures) | 5 blocks | later |

Unverified: the bake's share of the upload part (no timer); what the D3D11 submit/present spikes are; whether the render thread helps him at all (a `render_thread = off` log would say).
