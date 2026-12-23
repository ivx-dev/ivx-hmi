#!/bin/sh
set -eu
keys=$1
is() {
    said=$(sh "$keys" "$TEST_TMPDIR/plugin.yaml")
    [ "$said" = "$1" ] || { echo "found [$said], not [$1]" >&2; exit 1; }
}
cat > "$TEST_TMPDIR/plugin.yaml" <<'YAML'
name: x
settings:                  # key: none
  - {key: step, label: "Count by, key: no"}
  - {label: "Down", key: 'down'}
  - label: Over several lines
    key: "bbc"
    note: "Not a key: this"
  -
    key: a_1               # and key: not
view:
  key: elsewhere
YAML
is "a_1 bbc down step"
printf 'name: x\nview:\n  title: X\n' > "$TEST_TMPDIR/plugin.yaml"
is ""
