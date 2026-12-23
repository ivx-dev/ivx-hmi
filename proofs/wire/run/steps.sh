#!/bin/bash
# The spike's steps against a running stack:  P=<work> N=<instance> steps.sh
# The person's hand is ui.cmd, everything else is done from outside: signals, theia cast, tdb. What happened is read
# from the trace the processes wrote.
set -u
W=$P/ws/install/central/wire T=$W/trace.jsonl
child() { pgrep -P "$(cat $P/ws/install/central/supervisor.pid)" -x "$1" | head -1; }
lines() { grep -c -- "$1" $T; }
until_ok() { local end=$((SECONDS + ${2:-10})); while [ $SECONDS -lt $end ]; do eval "$1" && return 0; sleep 0.05; done; echo "TIMEOUT: $1"; return 1; }
more() { until_ok "[ \$(lines '$1') -gt $2 ]" "${3:-10}"; }
mark() { printf '{"step":"%s","radio":"%s","view":"%s","audiod":"%s"}\n' "$1" "$(child web_radio)" "$(child system_ui)" "$(child ivx_audiod)" | tee -a $T; }
hand() { printf '%s\n' "$1" > $W/ui.new; mv $W/ui.new $W/ui.cmd; }
report() { local n=$(lines '"report"'); hand report; more '"report"' $n; grep '"report"' $T | tail -1; }

until_ok "[ -n \"\$(child web_radio)\" ] && [ -n \"\$(child system_ui)\" ]" 20
mark "1 the view reads the state"; more '"from":"snapshot"' 0 20; report
mark "2 play: focus, mpd, events in order"; hand "play drone-zone"; more '"state":"playing"' 0; report
mark "3 300 actions in a row"; n=$(lines '"what":"answer"'); hand "next 300"; until_ok "[ \$(lines '\"what\":\"answer\"') -ge $((n + 300)) ]" 60; sleep 1; report
mark "4 the plugin's process stopped for 2 s while the view calls it"; report > /dev/null; p=$(child web_radio); n=$(lines '"what":"answer"'); kill -STOP $p; hand "next 1"; sleep 2; report; kill -CONT $p; more '"what":"answer"' $n; report
mark "5 a decision of the audio service"; theia cast RadioPlugin FocusDecision --instance $N --data '{"plugin":"web-radio","state":5}' > /dev/null; until_ok "tail -5 $T | grep -q '\"who\":\"view\".*paused'"; theia cast RadioPlugin FocusDecision --instance $N --data '{"plugin":"web-radio","state":6}' > /dev/null; sleep 2; report
mark "6 the plugin killed"; n=$(lines '"from":"snapshot"'); kill -9 $(child web_radio); more '"what":"lost"' 0; more '"from":"snapshot"' $n; report
mark "7 play again, then the view killed"; hand "play groove-salad"; sleep 2; n=$(lines '"from":"snapshot"'); kill -9 $(child system_ui); more '"from":"snapshot"' $n 20; sleep 1; report
mark "8 a person's action after that"; n=$(lines '"what":"answer"'); hand "next 1"; more '"what":"answer"' $n; sleep 1; report
mark "9 the audio service killed, then play"; kill -9 $(child ivx_audiod); sleep 1.5; n=$(lines '"who":"audiod","what":"focus"'); hand "stop"; sleep 1; hand "play drone-zone"; more '"who":"audiod","what":"focus"' $n; report
mark "10 the processes in tdb"; tdb -i $N ps
mark "11 memory"
for c in web_radio system_ui ivx_audiod; do echo "$c $(grep -E '^(Rss|Pss|Private_Dirty):' /proc/$(child $c)/smaps_rollup | awk '{printf "%s %s kB  ", $1, $2}') $(grep -E 'VmHWM|VmPeak|Threads' /proc/$(child $c)/status | tr -s '\t ' ' ' | tr '\n' ' ')"; done
mark "12 a crash leaves a record"
p=$(child web_radio); kill -SEGV $p; until_ok "[ -n \"\$(child web_radio)\" ] && [ \"\$(child web_radio)\" != $p ]"; ls $THEIA_TOMBSTONE_DIR; head -c 400 $THEIA_TOMBSTONE_DIR/* | strings | head -8
mark end
