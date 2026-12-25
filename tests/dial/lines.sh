#!/bin/sh
# lines.sh <run.sh> <dial_host> <lines.py>
exec timeout 50 python3 "$3" "$1" "$2"
