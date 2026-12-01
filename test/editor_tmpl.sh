#!/bin/sh
# the multi-slot templates (integral, limit, sum, product, d/dx at a point) through build-pc/editor-test: what the engine gets for each
# usage: sh test/editor_tmpl.sh build-pc/editor-test > out, make test diffs it with test/editor_tmpl.expected
B=$(realpath "$1")
run() { echo "== $*"; "$B" "$@" 2>&1; }

run tm:integral t:x
run tm:integral t:x D t:0 U t:3
run tm:integral t:x D t:0 U t:3 roundtrip
run tm:integral t:x L L bs
run tm:limit t:0 R t:x
run tm:derivat t:x R t:2
run tm:ncr t:5 D t:2
run tm:ncr t:5 D t:2 roundtrip
run tm:sum t:1 R t:4 R t:k fold arg
run tm:product t:1 R t:5 R t:k fold arg
