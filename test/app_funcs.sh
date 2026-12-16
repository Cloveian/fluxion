#!/bin/sh
# f(x)=body definitions: each line of test/app_funcs.cmds is a few statements, ; between them, typed into one run on the desktop's text keyboard with an empty store, so a definition is there for the statements after it. a line that was refused stays in the editor, so each statement is followed by select all and delete. FLX_ANSWER's lines for all of them
# usage: sh test/app_funcs.sh build-pc/fluxion-desktop > out, make test diffs it with test/app_funcs.expected
B=$(realpath "$1")
CMDS=${CMDS_FILE:-$(realpath "$(dirname "$0")/app_funcs.cmds")} # test/par.sh hands it one line
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
while IFS= read -r line; do
    case $line in ''|'#'*) continue ;; esac
    echo "== $line" | sed 's/[{]R[}]//g'
    rm -rf build-pc
    set --
    oldifs=$IFS
    IFS=';'
    : > args.txt
    for st in $line; do
        # {R} is a right arrow, nothing closes an exponent or a denominator on its own
        printf '%s\n' "$st" | awk '{ n = split($0, p, "[{]R[}]"); for(i = 1; i <= n; i++) { if(i > 1) print "key:right"; if(p[i] != "") print "type:" p[i] } }' >> args.txt
        printf 'key:enter\nkey:ctrl+a\nkey:del\n' >> args.txt
    done
    IFS=$oldifs
    while IFS= read -r a; do set -- "$@" "$a"; done < args.txt
    FLX_ANSWER=1 "$B" --png o.png "$@" 2>&1 | grep -aE '^(answer|message)' | tr -c '[:print:]\n' '?'
done < "$CMDS"
