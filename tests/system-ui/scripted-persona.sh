#!/bin/sh
# A scripted ivx.persona/1 peer for the System UI's contract tests. It answers
# each place line as $NINA_FIXTURE_DIR/mode says (read again per line), so a
# test can make it wrong, late, duplicate, silent or broken. Shell builtins
# only: the component gets a minimal environment.
d=$NINA_FIXTURE_DIR
echo start >> "$d/starts"
: > "$d/heard"
read mode < "$d/mode"
if [ "$mode" = noready ]; then
    while read line; do :; done
    exit 0
fi
case $mode in  # early-look-dark: "look dark" before the ready line, once
    early-*) l=${mode#early-}; echo ok > "$d/mode"; echo "${l%%-*} ${l#*-}" ;;
esac
case $mode in
    nopos*) echo "ivx.persona/1 ready ivx-nina nopos" ;;
    *) echo "ivx.persona/1 ready ivx-nina" ;;
esac
while read cmd rev x y w h v; do
    read mode < "$d/mode"
    if [ "$cmd" = speaks ]; then
        echo "speaks $rev" >> "$d/heard"
        case $mode in
            state-*) echo "state ${mode#state-}" ;;
        esac
        continue
    fi
    case $mode in
        ok) echo "applied $rev $x $y $w $h $v" ;;
        wrong) if [ "$v" = 1 ]; then echo "applied $rev 5 6 20 20 1"; else echo "applied $rev $x $y $w $h $v"; fi ;;
        dup) echo "applied $rev $x $y $w $h $v"; echo "applied $rev $x $y $w $h $v" ;;
        stale) echo "applied $((rev - 1)) $x $y $w $h $v" ;;
        future) echo "applied $((rev + 5)) $x $y $w $h $v" ;;
        nopos) echo "applied $rev - - $w $h $v" ;;
        noposwrong) if [ "$v" = 1 ]; then echo "applied $rev - - 20 20 1"; else echo "applied $rev - - $w $h $v"; fi ;;
        noposnumbers) echo "applied $rev $x $y $w $h $v" ;;
        dash) echo "applied $rev - - $w $h $v" ;;
        silent) ;;
        state-*) echo "applied $rev $x $y $w $h $v"; echo "state ${mode#state-}" ;;
        ask-*) echo "applied $rev $x $y $w $h $v"; echo ok > "$d/mode"; echo "ask ${mode#ask-}" ;;
        look-*) echo "applied $rev $x $y $w $h $v"; echo ok > "$d/mode"; echo "look ${mode#look-}" ;;
        daynight-*) echo "applied $rev $x $y $w $h $v"; echo ok > "$d/mode"; echo "daynight ${mode#daynight-}" ;;
        crash) exit 3 ;;
        long) printf 'applied %s %0300d\n' "$rev" 0 ;;
        flood) while :; do printf 'xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx'; done ;;
    esac
done
