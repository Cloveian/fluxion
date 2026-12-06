#!/bin/sh
# the same call typed twice is worked out once (FLX_WORK prints the work of each entry, 0 for one that came out of the history)
# usage: sh test/app_cache.sh build-pc/fluxion-desktop > out, make test diffs it with test/app_cache.expected
B=$(realpath "$1")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
FLX_WORK=1 FLX_ANSWER=1 "$B" --png o.png 'type:expand((x+1)^20' key:right 'type:)' key:enter 'type:expand((x+1)^20' key:right 'type:)' key:enter 'type:expand((x+2)^20' key:right 'type:)' key:enter 'type:sum(k,1<=k<=3)' key:enter 'type:sum(k,1<=k<=3)' key:enter 2>&1 | grep -aE '^work' | awk '{ print ($2 == 0 ? "again" : "worked") }'
