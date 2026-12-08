#!/bin/sh
# fails the nth allocation (PCAS_FAIL_ALLOC) for n = 1..2000 on a few rows, a crash or a hang is a site that can't take a NULL
# usage: sh test/oom_sweep.sh build-pc/fluxion
BIN=${1:-build-pc/fluxion}
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT

grep -v '^#' test/fluxion.tests | grep -v '^declare;' | awk 'NR % 40 == 1' | head -30 > "$D/rows.tests"
export BIN D
seq 1 2000 | xargs -P "$(nproc)" -I{} sh -c 'PCAS_FAIL_ALLOC={} timeout 30 "$BIN" test "$D/rows.tests" > /dev/null 2>&1; rc=$?; if [ $rc -ge 124 ] && [ $rc -le 159 ]; then echo "n={} rc=$rc"; fi' > "$D/bad"
sort -t= -k2 -n "$D/bad"
[ ! -s "$D/bad" ]
