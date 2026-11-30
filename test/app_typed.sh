#!/bin/sh
# the app's answers (FLX_ANSWER, a line each) to the lines in test/app_typed.cmds typed in on the desktop's text keyboard, one per line.
# typed in, not pasted: ^ and - open templates / negate their, so the lines stay clear of them
# usage: sh test/app_typed.sh build-pc/fluxion-desktop > out, make test diffs it with test/app_typed.expected
B=$(realpath "$1")
CMDS=$(realpath "$(dirname "$0")/app_typed.cmds")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
while IFS= read -r cmd; do
    case $cmd in ''|'#'*) continue ;; esac
    echo "== $cmd"
    FLX_ANSWER=1 "$B" --png o.png "type:$cmd" key:enter 2>&1 | grep -aE '^(answer|message)' | tr -c '[:print:]\n' '?'
done < "$CMDS"
