#!/bin/sh
# the desktop's button panel (F8) through clicks, 640x400 layout pixels so it fits. what each press sequence answers
# usage: sh test/keypad.sh build-pc/fluxion-desktop > out, make test diffs it with test/keypad.expected
B=$(realpath "$1")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
run() { echo "== $*"; FLX_ANSWER=1 "$B" --png o.png --size 640x400 "$@" 2>&1 | grep -aE '^(answer|message)'; }

# 7 + 3 enter
run key:f8 click:479,123 click:584,183 click:549,183 click:619,363
# the same clicks with the panel off hit nothing, then on
run click:479,123 key:f8 click:479,123 click:619,363
# int template, x in its body, enter
run key:f8 click:479,303 click:479,243 click:619,363
# the panel off again
run key:f8 key:f8 click:479,123 "type:5" key:enter
