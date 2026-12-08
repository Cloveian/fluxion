#!/bin/sh
# one of the test/app_*.sh scripts with each line of its .cmds file in a process of its own over every core, the output put back in order. same output as the script alone
# usage: sh test/par.sh test/app_steps.sh build-pc/fluxion-app test/app_steps.cmds > out
S=$1 B=$2 CMDS=$3
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
n=0
while IFS= read -r line; do
    case $line in ''|'#'*) continue ;; esac
    n=$((n + 1))
    printf '%s\n' "$line" > "$D/$n.cmds"
done < "$CMDS"
seq 1 "$n" | xargs -P "$(nproc)" -I{} sh -c 'CMDS_FILE="$1/$4.cmds" sh "$2" "$3" > "$1/$4.out" 2>&1' _ "$D" "$S" "$B" {}
for i in $(seq 1 "$n"); do cat "$D/$i.out"; done
