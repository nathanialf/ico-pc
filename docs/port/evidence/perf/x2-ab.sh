#!/bin/bash
# X2 A/B: each tiler flag on vs off, byte-identical (DATE_SNAPSHOT excepted), plus the pass/stats table, three dumps, two settings.
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
set -u
cd "${ICO_PC_ROOT:-.}"
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
T=build-host/linux-x64/port/render/rd_replay_tool
O=$SCRATCH/v0710/w2/x2ab; mkdir -p $O; : > $O/result.txt
run(){ mkdir -p $O/$1; flock $SCRATCH/replay.lock env ICO_RD_BLEND=fixed $2 timeout 900 $T $3 /dev/null --pass-dump $O/$1 --stats $4 > $O/$1.log 2>&1; }
cmp2(){ echo "-- $1 vs $2" >> $O/result.txt; /usr/bin/python3 $SCRATCH/v0710/cmp_dirs.py $O/$1 $O/$2 | grep -v identical >> $O/result.txt; }
for d in $SCRATCH/evidence-v079/95/loss-20261015-100428-lost.rddump $SCRATCH/pcsx2cmp/godrays/port/keep/rd-00720.rddump $SCRATCH/evidence-v079/102/frame-20261015-161933-v4251.rddump; do
  b=$(basename $(dirname $d))-$(basename $d .rddump)  # the parent folder too: the four corpus rd-00100 dumps apart
  for s in "orig:--aspect 4:3" "enh2x:--enhanced --aspect 4:3 --resolution 2x"; do
    tag=${s%%:*}; args=${s#*:}
    echo "== $b $tag" >> $O/result.txt
    run $b-$tag-alloff "ICO_RD_FOG_PATH=copy ICO_RD_DATE_PATH=snapshot ICO_RD_BLUR_FOLD=0" $d "$args"
    run $b-$tag-allon  "ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil ICO_RD_BLUR_FOLD=1" $d "$args"
    run $b-$tag-fog    "ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=snapshot ICO_RD_BLUR_FOLD=0" $d "$args"
    run $b-$tag-date   "ICO_RD_FOG_PATH=copy ICO_RD_DATE_PATH=stencil ICO_RD_BLUR_FOLD=0" $d "$args"
    run $b-$tag-fold   "ICO_RD_FOG_PATH=copy ICO_RD_DATE_PATH=snapshot ICO_RD_BLUR_FOLD=1" $d "$args"
    run $b-$tag-default "" $d "$args"
    cmp2 $b-$tag-alloff $b-$tag-fog; cmp2 $b-$tag-alloff $b-$tag-date; cmp2 $b-$tag-alloff $b-$tag-fold; cmp2 $b-$tag-alloff $b-$tag-allon
    for v in alloff allon default; do echo "   [$v] $(grep -h 'stats: [0-9]* draws' $O/$b-$tag-$v.log | sed 's/^.*stats: //' | cut -c1-120)" >> $O/result.txt; echo "   [$v] $(grep -h 'DATE snapshots\|glow' $O/$b-$tag-$v.log | sed 's/^.*stats: //' | tr '\n' ' ' | cut -c1-240)" >> $O/result.txt; grep -h "rd: fog: depth path\|rd: DATE:\|rd: blur fold" $O/$b-$tag-$v.log | sed "s/^/   [$v] /" | cut -c1-160 >> $O/result.txt; done
  done
done
echo done >> $O/result.txt
