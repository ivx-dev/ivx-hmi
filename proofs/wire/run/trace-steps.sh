#!/bin/bash
# The calls as tdb shows them. A node sends its trace to one fixed address (log[trace], instance 0), so this runs in a
# network namespace of its own (`unshare -Urn`), with Theia's log service ($LOG) beside the supervisor.
set -u  # with THEIA_TRACE=1 in the environment: switched on in a running node, a trace ends after one record
W=$P/ws/install/central/wire
hand() { printf '%s\n' "$1" > $W/ui.new; mv $W/ui.new $W/ui.cmd; }
export THEIA_PG_SUPERVISOR_INSTANCE=$N PYTHONUNBUFFERED=1
$LOG > $OUT/log-service.txt 2>&1 & log=$!
sleep 3
timeout 12 tdb -i $N tracecat > $OUT/tracecat.txt 2>&1 & c=$!
sleep 2
sleep 1; hand "play drone-zone"; sleep 2; hand stop
wait $c; kill $log
cat $OUT/tracecat.txt
