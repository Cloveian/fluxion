#!/bin/sh
# the steps page (FLX_STEPS, one line each) of the commands in test/app_steps.cmds, one per line
# usage: sh test/app_steps.sh build-pc/fluxion-app > out, make test diffs it with test/app_steps.expected
B=$(realpath "$1")
CMDS=${CMDS_FILE:-$(realpath "$(dirname "$0")/app_steps.cmds")} # test/par.sh hands it one line
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
while IFS= read -r cmd; do
    case $cmd in ''|'#'*) continue ;; esac
    echo "== $cmd"
    # graph opens the menu, enter takes show steps
    FLX_STEPS=1 "$B" --png o.png --scale 1 "clip:$cmd" "on+v" enter graph enter 2>&1 | grep -aE '^steps' | tr -c '[:print:]\n' '?'
done < "$CMDS"
