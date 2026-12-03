#!/bin/bash
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
cd "${ICO_PC_ROOT:-.}"
H=$SCRATCH/v0117/shadowres/harness
export TMPDIR=$SCRATCH/tmpdir
i=0
while read -r f; do
  i=$((i+1)); n=$(printf '%03d' $i)_$(basename "$f" | tr -c 'A-Za-z0-9._-\n' '_')
  echo "$f" > $H/lists/$n.path
  flock $SCRATCH/replay.lock nice -n 10 timeout 120 build-host/int-linux-x64/port/render/rd_replay_tool "$f" - --list --no-device > $H/lists/$n.list 2>&1
done < $H/dumps.txt
echo done > $H/lists/DONE
