> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# The camera rule against the PS2's region rule

Made by `tools/region_camera_report.py` (rd_replay_tool build-host/linux-x64/port/render/rd_replay_tool, dilate 1 GS pixel).
SCENE's differing pixels must lie in the CPU oracle's mask (`--region-mask`); the other targets are reported.

| dump-setting | SCENE pixels changed | outside the mask | present pixels changed | mask | targets changed | result |
| --- | --- | --- | --- | --- | --- | --- |
| frame-20261007-200706-v3086-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3086-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3100-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3100-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3112-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3112-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3126-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200706-v3126-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3139-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3139-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3153-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3153-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3167-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-200707-v3167-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v1985-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v1985-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v1995-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v1995-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v2004-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v2004-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v2011-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261007-210236-v2011-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| lightning-rd-00100-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| lightning-rd-00100-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| plain-rd-00100-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| plain-rd-00100-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| puddle-rd-00100-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| puddle-rd-00100-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| queen-rd-00100-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| queen-rd-00100-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| frame-20261015-161933-v4251-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 688x448 GS pixels | none | ok |
| frame-20261015-161933-v4251-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 688x448 GS pixels | none | ok |
| loss-20261015-100428-lost-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| loss-20261015-100428-lost-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261013-125037-v2227-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 2048x448 GS pixels | none | ok |
| frame-20261013-125037-v2227-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 2048x448 GS pixels | none | ok |
| rd-00720-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-00720-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| plain-rd-00300-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| plain-rd-00300-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rc1-frame-20261013-181358-v1279-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 688x448 GS pixels | none | ok |
| rc1-frame-20261013-181358-v1279-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 688x448 GS pixels | none | ok |
| rc1-frame-20261013-181400-v1358-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 688x448 GS pixels | none | ok |
| rc1-frame-20261013-181400-v1358-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 688x448 GS pixels | none | ok |
| rd-01076-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01076-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01077-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01077-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01078-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01078-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01079-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01079-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01080-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| rd-01080-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x512 GS pixels | none | ok |
| loss-loss-20261021-051127-lost-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 576x448 GS pixels | none | ok |
| loss-loss-20261021-051127-lost-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 576x448 GS pixels | none | ok |
| frame-20261025-221358-v2567-frame-20261025-221358-v2567-prev-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261025-221358-v2567-frame-20261025-221358-v2567-prev-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261025-221358-v2567-frame-20261025-221358-v2567-orig | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |
| frame-20261025-221358-v2567-frame-20261025-221358-v2567-enh2x43 | 0 | 0 | 0 | 0 triangles the PS2's rule drops and the camera's draws (red), 0 the PS2's draws and the camera's drops (green), 0 sprites (blue), 512x448 GS pixels | none | ok |

60 replays compared, 0 failed.
