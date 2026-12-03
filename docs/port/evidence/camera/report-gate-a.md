> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# The camera rule against the PS2's region rule

Made by `tools/region_camera_report.py` (rd_replay_tool build-host/linux-x64/port/render/rd_replay_tool, dilate 1 GS pixel).
SCENE's differing pixels must lie in the CPU oracle's mask (`--region-mask`); the other targets are reported.

| dump-setting | SCENE pixels changed | outside the mask | present pixels changed | mask | targets changed | result |
| --- | --- | --- | --- | --- | --- | --- |
| frame-20261007-200706-v3086-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3086-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3100-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3100-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3112-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3112-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3126-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3126-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3139-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3139-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3153-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3153-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3167-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3167-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v1985-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v1985-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v1995-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v1995-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v2004-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v2004-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v2011-original_4x3_1x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v2011-enhanced_4x3_2x | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |

22 replays compared, 0 failed.
