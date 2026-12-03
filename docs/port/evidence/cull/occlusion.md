> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# Occlusion: the hidden share of list 0

Tool `build-host/linux-x64/port/render/rd_replay_tool`, list `tools/occlusion_corpus.txt`, 33 dumps here (0 entries of the list not here), settings orig, enh2x43, GPU medians of 5 warm replays on `/usr/share/vulkan/icd.d/lvp_icd.json`. Measured by `rd_replay_tool --occlusion` (ICO_RD_VU_MERGE=0, ICO_RD_BLEND=fixed, the screen-prim runs off: one GPU draw a command), once as drawn and once under ICO_VK_DEPTH_ALWAYS=1. A draw command is hidden when every draw it made passed 0 samples; hidden by the depth when it is hidden as drawn and not with every depth test passing; it draws nothing when it is hidden either way (outside the view or the scissor, every fragment discarded: no occlusion test saves it). Timed and compared under ICO_RD_BLEND=fixed with the draw merges on. The drop is (plain - NOP) / plain of list 0's GPU time with the commands hidden by the depth left out; the VU pre-pass is timed apart (the NOPs shorten it too). Identical: every target of `--pass-dump` with all hidden commands left out, and with those hidden by the depth, equal to the plain one byte for byte.

| # | dump | setting | draws | hidden | % | by the depth | % | draw nothing | triangles | by the depth | % | list 0 ms | NOP ms | drop % | pre-pass ms | NOP ms | identical | note |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | ico-dumps/frame-20261007-200706-v3086.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 4.296 | 3.219 | 25.1 | 11.375 | 8.929 | yes |  |
| 2 | ico-dumps/frame-20261007-200706-v3086.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 8.243 | 8.329 | -1.0 | 9.257 | 9.371 | yes |  |
| 3 | ico-dumps/frame-20261007-200706-v3100.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 3.327 | 3.665 | -10.2 | 9.168 | 9.642 | yes |  |
| 4 | ico-dumps/frame-20261007-200706-v3100.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 9.840 | 8.523 | 13.4 | 9.274 | 9.142 | yes |  |
| 5 | ico-dumps/frame-20261007-200706-v3112.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 3.254 | 3.806 | -17.0 | 9.151 | 9.104 | yes |  |
| 6 | ico-dumps/frame-20261007-200706-v3112.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 8.842 | 10.036 | -13.5 | 9.535 | 8.999 | yes |  |
| 7 | ico-dumps/frame-20261007-200706-v3126.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 3.250 | 3.402 | -4.7 | 9.203 | 9.026 | yes |  |
| 8 | ico-dumps/frame-20261007-200706-v3126.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 8.610 | 8.139 | 5.5 | 9.097 | 8.665 | yes |  |
| 9 | ico-dumps/frame-20261007-200707-v3139.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 3.232 | 3.607 | -11.6 | 10.154 | 9.606 | yes |  |
| 10 | ico-dumps/frame-20261007-200707-v3139.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 8.981 | 8.679 | 3.4 | 9.273 | 9.160 | yes |  |
| 11 | ico-dumps/frame-20261007-200707-v3153.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 3.471 | 3.465 | 0.2 | 9.301 | 9.378 | yes |  |
| 12 | ico-dumps/frame-20261007-200707-v3153.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 8.602 | 9.607 | -11.7 | 9.199 | 9.309 | yes |  |
| 13 | ico-dumps/frame-20261007-200707-v3167.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 3.353 | 4.038 | -20.4 | 9.380 | 9.499 | yes |  |
| 14 | ico-dumps/frame-20261007-200707-v3167.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 8.655 | 8.546 | 1.3 | 9.067 | 9.067 | yes |  |
| 15 | ico-dumps/frame-20261007-210236-v1985.rddump | orig | 8 | 1 | 12.5 | 1 | 12.5 | 0 | 1340 | 60 | 4.5 | 2.115 | 2.164 | -2.3 | 8.930 | 7.969 | yes |  |
| 16 | ico-dumps/frame-20261007-210236-v1985.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 5.150 | 4.923 | 4.4 | 9.105 | 8.995 | yes |  |
| 17 | ico-dumps/frame-20261007-210236-v1995.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 2.085 | 2.096 | -0.5 | 9.258 | 9.018 | yes |  |
| 18 | ico-dumps/frame-20261007-210236-v1995.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 5.173 | 4.886 | 5.5 | 9.379 | 9.158 | yes |  |
| 19 | ico-dumps/frame-20261007-210236-v2004.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 2.033 | 1.919 | 5.6 | 9.319 | 8.610 | yes |  |
| 20 | ico-dumps/frame-20261007-210236-v2004.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 5.120 | 4.967 | 3.0 | 9.100 | 9.128 | yes |  |
| 21 | ico-dumps/frame-20261007-210236-v2011.rddump | orig | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 2.108 | 2.153 | -2.1 | 9.144 | 9.312 | yes |  |
| 22 | ico-dumps/frame-20261007-210236-v2011.rddump | enh2x43 | 8 | 0 | 0.0 | 0 | 0.0 | 0 | 1340 | 0 | 0.0 | 5.659 | 5.007 | 11.5 | 9.402 | 9.074 | yes |  |
| 23 | ico-dumps/164/frame-20261030-091938-v5836.rddump | orig | 1187 | 656 | 55.3 | 18 | 1.5 | 638 | 41318 | 1102 | 2.7 | 29.464 | 29.398 | 0.2 | 42.145 | 40.174 | yes |  |
| 24 | ico-dumps/164/frame-20261030-091938-v5836.rddump | enh2x43 | 1187 | 654 | 55.1 | 18 | 1.5 | 636 | 41318 | 1102 | 2.7 | 42.715 | 39.432 | 7.7 | 42.300 | 40.693 | yes |  |
| 25 | dist/frame-20261028-105852-v4103.zip | orig | 794 | 523 | 65.9 | 15 | 1.9 | 508 | 36180 | 448 | 1.2 | 27.261 | 24.027 | 11.9 | 46.277 | 43.279 | yes |  |
| 26 | dist/frame-20261028-105852-v4103.zip | enh2x43 | 794 | 522 | 65.7 | 14 | 1.8 | 508 | 36180 | 440 | 1.2 | 34.964 | 34.076 | 2.5 | 44.100 | 44.030 | yes |  |
| 27 | dist/frame-20261028-151709-v2199.zip | orig | 603 | 435 | 72.1 | 14 | 2.3 | 421 | 25981 | 576 | 2.2 | 20.971 | 22.838 | -8.9 | 31.618 | 30.209 | yes |  |
| 28 | dist/frame-20261028-151709-v2199.zip | enh2x43 | 603 | 434 | 72.0 | 13 | 2.2 | 421 | 25981 | 568 | 2.2 | 33.744 | 30.528 | 9.5 | 31.719 | 31.099 | yes |  |
| 29 | dist/frame-20261028-173610-v4657.zip | orig | 882 | 611 | 69.3 | 17 | 1.9 | 594 | 37442 | 694 | 1.9 | 24.229 | 24.109 | 0.5 | 46.022 | 45.078 | yes |  |
| 30 | dist/frame-20261028-173610-v4657.zip | enh2x43 | 882 | 610 | 69.2 | 16 | 1.8 | 594 | 37442 | 613 | 1.6 | 35.611 | 34.895 | 2.0 | 45.901 | 43.346 | yes |  |
| 31 | scratch/v097/evidence/163/frame/frame-20261031-211530-v10103.rddump | orig | 1101 | 946 | 85.9 | 5 | 0.5 | 941 | 51023 | 9600 | 18.8 | 23.455 | 19.982 | 14.8 | 45.845 | 39.751 | yes |  |
| 32 | scratch/v097/evidence/163/frame/frame-20261031-211530-v10103.rddump | enh2x43 | 1101 | 945 | 85.8 | 5 | 0.5 | 940 | 51023 | 9600 | 18.8 | 27.882 | 22.733 | 18.5 | 47.241 | 37.033 | yes |  |
| 33 | scratch/v097/evidence/173/frame/frame-20261031-092256-v1700.rddump | orig | 376 | 266 | 70.7 | 18 | 4.8 | 248 | 28023 | 1084 | 3.9 | 28.140 | 27.862 | 1.0 | 47.827 | 46.504 | yes |  |
| 34 | scratch/v097/evidence/173/frame/frame-20261031-092256-v1700.rddump | enh2x43 | 376 | 261 | 69.4 | 16 | 4.3 | 245 | 28023 | 970 | 3.5 | 38.219 | 35.085 | 8.2 | 45.253 | 43.591 | yes |  |
| 35 | scratch/evidence-v079/102/frame-20261015-161933-v4251.rddump | orig | 368 | 273 | 74.2 | 18 | 4.9 | 255 | 27345 | 1801 | 6.6 | 27.176 | 28.271 | -4.0 | 46.105 | 46.685 | yes |  |
| 36 | scratch/evidence-v079/102/frame-20261015-161933-v4251.rddump | enh2x43 | 368 | 273 | 74.2 | 18 | 4.9 | 255 | 27345 | 1801 | 6.6 | 33.190 | 33.293 | -0.3 | 44.879 | 43.680 | yes |  |
| 37 | scratch/issue-drafts/deja/frame-20261013-125037-v2227.rddump | orig | 1802 | 1182 | 65.6 | 0 | 0.0 | 1182 | 51977 | 0 | 0.0 | 25.543 | 29.085 | -13.9 | 62.954 | 65.344 | yes |  |
| 38 | scratch/issue-drafts/deja/frame-20261013-125037-v2227.rddump | enh2x43 | 1802 | 1182 | 65.6 | 0 | 0.0 | 1182 | 51977 | 0 | 0.0 | 44.605 | 42.770 | 4.1 | 59.726 | 61.932 | yes |  |
| 39 | scratch/issue-drafts/issue-91/rc1/frame-20261013-181358-v1279.rddump | orig | 368 | 273 | 74.2 | 18 | 4.9 | 255 | 27345 | 1801 | 6.6 | 26.294 | 26.863 | -2.2 | 45.916 | 44.153 | yes |  |
| 40 | scratch/issue-drafts/issue-91/rc1/frame-20261013-181358-v1279.rddump | enh2x43 | 368 | 273 | 74.2 | 18 | 4.9 | 255 | 27345 | 1801 | 6.6 | 35.323 | 35.273 | 0.1 | 45.296 | 43.270 | yes |  |
| 41 | scratch/issue-drafts/issue-91/rc1/frame-20261013-181400-v1358.rddump | orig | 368 | 273 | 74.2 | 18 | 4.9 | 255 | 27345 | 1801 | 6.6 | 26.850 | 26.057 | 3.0 | 44.881 | 44.313 | yes |  |
| 42 | scratch/issue-drafts/issue-91/rc1/frame-20261013-181400-v1358.rddump | enh2x43 | 368 | 273 | 74.2 | 18 | 4.9 | 255 | 27345 | 1801 | 6.6 | 33.122 | 34.345 | -3.7 | 45.093 | 44.805 | yes |  |
| 43 | scratch/v091/evidence/146/frame-20261025-221358-v2567/frame-20261025-221358-v2567.rddump | orig | 407 | 320 | 78.6 | 10 | 2.5 | 310 | 42183 | 358 | 0.8 | 26.895 | 26.279 | 2.3 | 64.762 | 58.264 | yes |  |
| 44 | scratch/v091/evidence/146/frame-20261025-221358-v2567/frame-20261025-221358-v2567.rddump | enh2x43 | 407 | 320 | 78.6 | 10 | 2.5 | 310 | 42183 | 358 | 0.8 | 32.679 | 31.267 | 4.3 | 60.968 | 59.207 | yes |  |
| 45 | scratch/pcsx2cmp/godrays/port2/keep/rd-00430.rddump | orig | 24 | 13 | 54.2 | 1 | 4.2 | 12 | 8787 | 107 | 1.2 | 10.689 | 11.315 | -5.9 | 30.115 | 31.937 | yes |  |
| 46 | scratch/pcsx2cmp/godrays/port2/keep/rd-00430.rddump | enh2x43 | 24 | 13 | 54.2 | 1 | 4.2 | 12 | 8787 | 107 | 1.2 | 18.428 | 15.953 | 13.4 | 29.524 | 29.437 | yes |  |
| 47 | scratch/pcsx2cmp/godrays/port2/keep/rd-00574.rddump | orig | 41 | 34 | 82.9 | 0 | 0.0 | 34 | 17258 | 0 | 0.0 | 17.899 | 16.770 | 6.3 | 41.004 | 39.644 | yes |  |
| 48 | scratch/pcsx2cmp/godrays/port2/keep/rd-00574.rddump | enh2x43 | 41 | 34 | 82.9 | 0 | 0.0 | 34 | 17258 | 0 | 0.0 | 30.810 | 28.945 | 6.1 | 39.310 | 41.324 | yes |  |
| 49 | scratch/pcsx2cmp/godrays/port2/keep/rd-00718.rddump | orig | 76 | 41 | 53.9 | 0 | 0.0 | 41 | 25949 | 0 | 0.0 | 21.074 | 20.886 | 0.9 | 36.244 | 36.468 | yes |  |
| 50 | scratch/pcsx2cmp/godrays/port2/keep/rd-00718.rddump | enh2x43 | 76 | 41 | 53.9 | 0 | 0.0 | 41 | 25949 | 0 | 0.0 | 33.009 | 35.184 | -6.6 | 34.305 | 36.481 | yes |  |
| 51 | scratch/pcsx2cmp/godrays/port2/keep/rd-00910.rddump | orig | 81 | 13 | 16.0 | 4 | 4.9 | 9 | 25714 | 84 | 0.3 | 25.603 | 25.255 | 1.4 | 39.995 | 40.719 | yes |  |
| 52 | scratch/pcsx2cmp/godrays/port2/keep/rd-00910.rddump | enh2x43 | 81 | 13 | 16.0 | 4 | 4.9 | 9 | 25714 | 84 | 0.3 | 37.617 | 37.728 | -0.3 | 38.474 | 39.762 | yes |  |
| 53 | scratch/pcsx2cmp/godrays/port2/keep/rd-01006.rddump | orig | 51 | 30 | 58.8 | 3 | 5.9 | 27 | 17817 | 1731 | 9.7 | 20.833 | 17.922 | 14.0 | 26.950 | 29.378 | yes |  |
| 54 | scratch/pcsx2cmp/godrays/port2/keep/rd-01006.rddump | enh2x43 | 51 | 30 | 58.8 | 3 | 5.9 | 27 | 17817 | 1731 | 9.7 | 38.624 | 32.307 | 16.4 | 26.345 | 25.599 | yes |  |
| 55 | scratch/pcsx2cmp/godrays/port2/keep/rd-01078.rddump | orig | 173 | 99 | 57.2 | 22 | 12.7 | 77 | 34837 | 2776 | 8.0 | 28.198 | 26.646 | 5.5 | 54.131 | 53.731 | yes |  |
| 56 | scratch/pcsx2cmp/godrays/port2/keep/rd-01078.rddump | enh2x43 | 173 | 99 | 57.2 | 22 | 12.7 | 77 | 34837 | 2776 | 8.0 | 36.747 | 34.782 | 5.3 | 55.187 | 50.548 | yes |  |
| 57 | scratch/pcsx2cmp/godrays/port2/keep/rd-01222.rddump | orig | 102 | 31 | 30.4 | 6 | 5.9 | 25 | 23780 | 758 | 3.2 | 21.896 | 23.156 | -5.8 | 34.739 | 34.133 | yes |  |
| 58 | scratch/pcsx2cmp/godrays/port2/keep/rd-01222.rddump | enh2x43 | 102 | 31 | 30.4 | 6 | 5.9 | 25 | 23780 | 758 | 3.2 | 31.751 | 34.440 | -8.5 | 34.125 | 32.699 | yes |  |
| 59 | scratch/pcsx2cmp/godrays/port2/keep/rd-01450.rddump | orig | 177 | 99 | 55.9 | 1 | 0.6 | 98 | 28291 | 90 | 0.3 | 23.727 | 23.607 | 0.5 | 48.808 | 47.400 | yes |  |
| 60 | scratch/pcsx2cmp/godrays/port2/keep/rd-01450.rddump | enh2x43 | 177 | 99 | 55.9 | 1 | 0.6 | 98 | 28291 | 90 | 0.3 | 29.001 | 29.880 | -3.0 | 46.733 | 45.838 | yes |  |
| 61 | scratch/pcsx2cmp/godrays/port2/keep/rd-01762.rddump | orig | 137 | 95 | 69.3 | 3 | 2.2 | 92 | 30536 | 1062 | 3.5 | 18.432 | 17.742 | 3.7 | 50.824 | 49.660 | yes |  |
| 62 | scratch/pcsx2cmp/godrays/port2/keep/rd-01762.rddump | enh2x43 | 137 | 95 | 69.3 | 3 | 2.2 | 92 | 30536 | 1062 | 3.5 | 23.342 | 21.922 | 6.1 | 51.811 | 50.445 | yes |  |
| 63 | scratch/pcsx2cmp/godrays/port2/keep/rd-02098.rddump | orig | 172 | 86 | 50.0 | 8 | 4.7 | 78 | 35958 | 216 | 0.6 | 26.505 | 25.484 | 3.9 | 52.664 | 52.062 | yes |  |
| 64 | scratch/pcsx2cmp/godrays/port2/keep/rd-02098.rddump | enh2x43 | 172 | 86 | 50.0 | 8 | 4.7 | 78 | 35958 | 216 | 0.6 | 32.108 | 32.893 | -2.4 | 53.136 | 51.908 | yes |  |
| 65 | scratch/pcsx2cmp/godrays/port2/keep/rd-02254.rddump | orig | 172 | 85 | 49.4 | 10 | 5.8 | 75 | 36472 | 358 | 1.0 | 27.123 | 26.692 | 1.6 | 57.243 | 54.790 | yes |  |
| 66 | scratch/pcsx2cmp/godrays/port2/keep/rd-02254.rddump | enh2x43 | 172 | 85 | 49.4 | 10 | 5.8 | 75 | 36472 | 358 | 1.0 | 32.109 | 31.721 | 1.2 | 54.030 | 54.115 | yes |  |

## Medians

| rows | by the depth: draws % | triangles % | list 0 GPU drop % | any reason: draws % | triangles % |
|---|---|---|---|---|---|
| all (66 measured, 66 timed) | 1.6 | 0.7 | 1.3 | 54.2 | 41.9 |
| orig (33 measured, 33 timed) | 1.9 | 0.8 | 0.5 | 54.2 | 41.9 |
| enh2x43 (33 measured, 33 timed) | 1.5 | 0.6 | 3.4 | 54.2 | 41.9 |

## The gate

The median share hidden by the depth >= 15 % of the list-0 draws AND >= 10 % of the list-0 triangles over the gameplay dumps AND the NOP replay's list-0 GPU time on lavapipe drops >= 10 %, every compared pass dump identical (the medians over all measured rows, both settings).

**FAIL: occlusion culling is not built; the numbers go into RENDER.md** (by the depth: draws 1.6 %, triangles 0.7 %; list 0 GPU drop 1.3 %)

Judged on the share hidden for any reason (draws 54.2 %, triangles 41.9 %) the gate would fail.
