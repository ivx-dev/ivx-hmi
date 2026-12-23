#!/bin/bash
# P=<work> start.sh NAME: puts the Qt program and the module into the installed stack, starts it in a free supervisor
# instance (INSTANCES says which to try), runs the steps, stops it and keeps the evidence in $P/runs/NAME.
set -u
here=$(dirname "$0") I=$P/ws/install/central out=$P/runs/$1
mkdir -p $out $I/wire /tmp/theia
free=
for N in ${INSTANCES:-7 8 9 10 11 12 13 14 15}; do
  tipc nametable show | awk -v n=$N '$1==2147614721 && $2==n {f=1} END {exit f}' && free=$N && break
done
[ -n "$free" ] || { echo "no supervisor instance is free"; exit 3; }
echo "instance $N"
cp $P/view/system_ui $I/releases/local/bin/system_ui
cp $MODULE $I/wire/nina-radio.wasm
: > $I/wire/trace.jsonl
python3 $here/fake_mpd.py $I/wire/mpd.sock & mpd=$!
export THEIA_TOMBSTONE_DIR=$(cd $out && pwd)/tombstones; mkdir -p $THEIA_TOMBSTONE_DIR; rm -f $THEIA_TOMBSTONE_DIR/*
theia start -d --instance $N > $out/start.log 2>&1; echo "start $?"
N=$N OUT=$out bash $here/${2:-steps.sh} 2>&1 | tee $out/steps.txt
theia stop --instance $N > $out/stop.log 2>&1; echo "stop $?"
kill $mpd
cp $I/wire/trace.jsonl $out/; cp $I/supervisor.log $out/ 2>/dev/null
