#!/bin/sh
# The reader at the player's two ports, as it would be at a board's: configured with config/cabin.cfg, then somebody comes,
# sits still, the port falls silent, frames break, and nobody is there.
set -eu
reader=$PWD/$1 player=$PWD/$2 cfg=$PWD/$3
cd "$TEST_TMPDIR"
fail() { echo "FAIL $*"; echo "--- what the reader said"; cat said errors; exit 1; }
cat > places <<'P'
place 1 -1 0 0.5 1.5 -1 1
place 2  0 1 0.5 1.5 -1 1
come 0.6
empty 2
gone 6
P
running=
trap 'for p in $running; do kill "$p" 2>/dev/null || :; done' EXIT

"$player" --places places --dir . empty:3 person:1:3 still:1:9 silent:3 person:2:3 broken:3 empty:9 > player.log 2>&1 &
p=$!; running=$p
n=0; until [ -e data ] && [ -e commands ]; do n=$((n + 1)); [ $n -lt 100 ] || { cat player.log; exit 1; }; sleep 0.1; done
"$reader" --places places --data data --commands commands --config "$cfg" --for 37 --frames > said 2> errors &
r=$!; running="$p $r"
wait "$r" || fail "the reader ended badly"

# The states in their order, whatever else a line says.
sed 's/,[^ ]*//g' said | uniq > states
cat > wanted <<'W'
well=no 1=not-known 2=not-known
well=yes 1=not-known 2=not-known
well=yes 1=empty 2=empty
well=yes 1=somebody 2=empty
well=no 1=not-known 2=not-known
well=yes 1=not-known 2=not-known
well=yes 1=not-known 2=somebody
well=no 1=not-known 2=not-known
well=yes 1=not-known 2=not-known
well=yes 1=empty 2=empty
well=no 1=not-known 2=not-known
W
diff wanted states || fail "other states"
grep -q '^well=yes 1=somebody,sure=[0-9.]*s,moves=yes' said || fail "no movement of the person"
grep -q '^well=yes 1=somebody,sure=[0-9.]*s,moves=no' said || fail "no stillness of the person"
# Only such lines: no point and no count of anything about a person.
! grep -vE '^well=(yes|no)( [0-9]+=(empty|somebody|not-known),sure=(never|[0-9]+\.[0-9]s),moves=(yes|no|not-known))+$' said || fail "a line of another form"
! grep -vE '^(frames=[0-9]+ broken=[0-9]+|data: .*)$' errors || fail "something else on stderr"
wait "$p" || fail "the player ended badly"

# The board is pulled out in the middle of a frame and comes back, and the reader comes to it in the middle of another: it says
# that it does not know, opens the port and configures the board anew, and takes the first whole frame. Nothing of the half
# frame of before is left to spoil it (broken=0).
"$player" --places places --dir . --cut person:1:3 > player.log 2>&1 &
p=$!; running=$p
n=0; until [ -e data ] && [ -e commands ]; do n=$((n + 1)); [ $n -lt 100 ] || exit 1; sleep 0.1; done
"$reader" --places places --data data --commands commands --config "$cfg" --for 18 --frames > said 2> errors &
r=$!; running="$p $r"
wait "$p" || fail "the player ended badly"
sleep 3
"$player" --places places --dir . --mid person:2:15 > player.log 2>&1 &
p=$!; running="$p $r"
wait "$r" || fail "the reader ended badly"
kill "$p" 2>/dev/null || :
wait "$p" || :
sed 's/,[^ ]*//g' said | uniq > states
# What else is said between these three depends on when the lines fall; these come in this order.
awk '/^well=yes 1=somebody/ && at == 0 {at = 1}
     /^well=no 1=not-known 2=not-known$/ && at == 1 {at = 2}
     /^well=yes .* 2=somebody$/ && at == 2 {at = 3}
     END {exit at != 3}' states || fail "not: somebody, not known, somebody at the other place"
grep -q '^data: gone$' errors || fail "the gone port is not said"
grep -q '^frames=' errors || fail "no count of the frames"
! grep '^frames=' errors | grep -v ' broken=0$' || fail "a broken frame: what was half was not forgotten"
echo "PASS the board goes and comes back"

# A configuration that the board refuses: said, and no state but not known.
"$player" --places places --dir . empty:9 > player.log 2>&1 &
p=$!; running=$p
n=0; until [ -e data ] && [ -e commands ]; do n=$((n + 1)); [ $n -lt 100 ] || exit 1; sleep 0.1; done
sed 's/^frameCfg.*/frameCfg 0 2 64/' "$cfg" > short.cfg
"$reader" --places places --data data --commands commands --config short.cfg --for 3 > said 2> errors || fail "the reader ended badly"
grep -q 'not configured: "frameCfg 0 2 64": the board refused it' errors || fail "the refusal is not said"
[ "$(cat said)" = "well=no 1=not-known,sure=never,moves=not-known 2=not-known,sure=never,moves=not-known" ] || fail "states without a board"
echo "PASS the reader at the player"
