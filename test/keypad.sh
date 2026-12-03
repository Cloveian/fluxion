#!/bin/sh
# the desktop's button panel (open at the start, F8 toggles it) through clicks, 640x400 layout pixels so it fits. what each press sequence answers
# usage: sh test/keypad.sh build-pc/fluxion-desktop > out, make test diffs it with test/keypad.expected
B=$(realpath "$1")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
# fresh dir each, tab and switch are kept where it runs
run() { echo "== $*"; (cd "$(mktemp -d -p "$D")" && FLX_ANSWER=1 "$B" --png o.png --size 640x400 "$@" 2>&1) | grep -aE '^(answer|message)'; }

# it's on from the start, under the input line: the digits tab, 7 + 3 enter
run click:537,316 click:33,335 click:222,335 click:159,373 click:600,373
# off (F8) the same clicks hit nothing, then on again
run key:f8 click:33,335 key:f8 click:537,316 click:33,335 click:600,373
# int template on the main tab, x in its body from the digits tab, enter
run click:474,354 click:537,316 click:474,335 click:600,373
# off, typing still works
run key:f8 click:33,335 "type:5" key:enter
