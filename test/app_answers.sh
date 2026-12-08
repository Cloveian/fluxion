#!/bin/sh
# the app's answers (FLX_ANSWER, a line each) to the commands in test/app_answers.cmds, one per line
# usage: sh test/app_answers.sh build-pc/fluxion-app > out, make test diffs it with test/app_answers.expected
B=$(realpath "$1")
CMDS=$(realpath "$(dirname "$0")/app_answers.cmds")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
# one process per command over every core, each in a dir of its own, the answers put back in order
n=0
while IFS= read -r cmd; do
    case $cmd in ''|'#'*) continue ;; esac
    n=$((n + 1))
    printf '%s\n' "$cmd" > "$D/$n.cmd"
done < "$CMDS"
seq 1 $n | xargs -P "$(nproc)" -I{} sh -c '
    mkdir "$1/d$2" && cd "$1/d$2" || exit 1
    cmd=$(cat "$1/$2.cmd")
    { echo "== $cmd"
      FLX_ANSWER=1 "$3" --png o.png --scale 1 "clip:$cmd" "on+v" enter 2>&1 | grep -aE "^(answer|message)" | tr -c "[:print:]\n" "?"    # the integral sign and friends are bytes, not text
    } > "$1/$2.out"' _ "$D" {} "$B"
for i in $(seq 1 $n); do cat "$D/$i.out"; done
