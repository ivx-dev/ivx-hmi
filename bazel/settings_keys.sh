#!/bin/sh
# settings_keys.sh plugin.yaml: the keys under `settings:`, sorted, in one line. However they are written: a setting
# in one line or over several, the key anywhere in it, in quotes or not.
sed -n '/^settings:/,/^[a-z]/{s/["'\'']\([a-z0-9_]*\)["'\'']/\1/g; s/"[^"]*"//g; s/ #.*//; p}' "$1" |
    grep -oE '(^|[ {,])key: *[a-z0-9_]+' | sed 's/.*key: *//' | LC_ALL=C sort | xargs
