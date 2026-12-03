#!/bin/bash
# issue 203 LINES reproduction matrix (lavapipe, serial, under the game-run lock)
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
cd $SCRATCH/v0112/evidence/203
T=${ICO_PC_ROOT:-.}/build-host/int-linux-x64/port/render/rd_replay_tool
D=lines/frame-20261109-174623-v14553.rddump
P=lines/frame-20261109-174623-v14553-prev.rddump
B=lines/frame-20261109-174623-v14553-blended.rddump
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
R=lines-work/runs
base="--enhanced --present 2560x1440 --full-pixel --water-sharp --filter anisotropic --full-height"
run() { name=$1; shift; flock $SCRATCH/game-run.lock nice "$@" > $R/$name.log 2>&1; echo "$name rc=$?" >> $R/rc.txt; }
export ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil
run B64 $T $D $R/B64.png $base --fsr3 quality 80 --interp 1 $P --presents 64
run C8 $T $D $R/C8.png $base --fsr3 quality 80 --repeat 8
run Dbl $T $B $R/Dbl.png $base --fsr3 quality 80 --prev $D
run Eq0 $T $D $R/Eq0.png $base --fsr3 quality 0 --interp 1 $P --presents 8
run Fnat $T $D $R/Fnat.png $base --fsr3 native 80 --interp 1 $P --presents 8
run Gnows $T $D $R/Gnows.png --enhanced --present 2560x1440 --full-pixel --filter anisotropic --full-height --fsr3 quality 80 --interp 1 $P --presents 8
run H1080 $T $D $R/H1080.png --enhanced --present 1920x1080 --full-pixel --water-sharp --filter anisotropic --full-height --fsr3 quality 80 --interp 1 $P --presents 8
run Inofsr $T $D $R/Inofsr.png $base
run Kscene $T $D $R/Kscene.png $base --fsr3 quality 80 --target SCENE
mkdir -p $R/pd; run Lpd $T $D - $base --fsr3 quality 80 --pass-dump $R/pd
unset ICO_RD_FOG_PATH ICO_RD_DATE_PATH
run Jinplace $T $D $R/Jinplace.png $base --fsr3 quality 80 --interp 1 $P --presents 8
echo done >> $R/rc.txt
