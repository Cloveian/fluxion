#!/bin/sh
# the multi-slot templates (integral, limit, sum, product, d/dx at a point) through build-pc/editor-test: what the engine gets for each
# usage: sh test/editor_tmpl.sh build-pc/editor-test > out, make test diffs it with test/editor_tmpl.expected
B=$(realpath "$1")
run() { echo "== $*"; "$B" "$@" 2>&1; }

run tm:integral t:x
run tm:integral t:x D t:0 U t:3
run tm:integral t:x D t:0 U t:3 roundtrip
run tm:integral t:x L L bs
run tm:limit t:x tab t:x tab t:0
run tm:derivat t:x R t:2
run tm:ncr t:5 D t:2
run tm:ncr t:5 D t:2 roundtrip
run tm:sum t:k tab t:k tab t:1 tab t:4 fold arg
run tm:sum t:k U t:4 D t:1 fold arg
run tm:product t:k tab t:k tab t:1 tab t:5 fold arg
run tm:integral t:x tab t:x tab t:0 tab t:3
# sin^4(x) as a textbook writes it, the parser gets (sin(x))^4. sin^-1(x) is asin(x)
run t:sin pow t:4 R t:'(x)'
run t:2 t:sin pow t:2 R t:'(x)' t:+ t:cos pow t:2 R t:'(x)'
run t:sin pow t:- t:1 R t:'(1)'
run t:ln pow t:2 R t:'(e)'
run t:sin pow t:2 R t:'(' t:cos pow t:2 R t:'(x)' t:')'
# tab goes box to box in the order they're filled and out of the template after the last one, shift+tab back and out in front. a comma is a comma
run tm:integral t:x tab t:x tab t:0 tab t:3 tab t:+ t:1
run tm:integral t:x tab t:x tab t:0 tab t:3 btab btab btab btab t:2
run tm:integral t:f t:, t:g
run frac t:1 tab t:2 tab t:+ t:3
