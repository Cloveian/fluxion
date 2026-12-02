#!/bin/sh
# f(x)=body definitions: each line of test/app_funcs.cmds is a few statements, ; between them, typed into one run on the desktop's text keyboard with an empty store, so a definition is there for the lines after it. a line that was refused stays in the editor, so each statement is followed by select all and delete. FLX_ANSWER's lines for all of them
# usage: sh test/app_funcs.sh build-pc/fluxion-desktop > out, make test diffs it with test/app_funcs.expected
B=$(realpath "$1")
CMDS=$(realpath "$(dirname "$0")/app_funcs.cmds")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
while IFS= read -r line; do
    case $line in ''|'#'*) continue ;; esac
    echo "== $line"
    rm -rf build-pc
    set --
    oldifs=$IFS
    IFS=';'
    for st in $line; do
        set -- "$@" "type:$st" key:enter key:ctrl+a key:del
    done
    IFS=$oldifs
    FLX_ANSWER=1 "$B" --png o.png "$@" 2>&1 | grep -aE '^(answer|message)' | tr -c '[:print:]\n' '?'
done < "$CMDS"
