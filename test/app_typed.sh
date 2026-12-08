#!/bin/sh
# the app's answers (FLX_ANSWER, a line each) to the lines in test/app_typed.cmds typed in on the desktop's text keyboard, one per line.
# typed in, not pasted: ^ and / open templates that stay open till a right arrow, {R} in a line, and - after an operator is a negate
# usage: sh test/app_typed.sh build-pc/fluxion-desktop > out, make test diffs it with test/app_typed.expected
B=$(realpath "$1")
CMDS=${CMDS_FILE:-$(realpath "$(dirname "$0")/app_typed.cmds")} # test/par.sh hands it one line
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
while IFS= read -r cmd; do
    case $cmd in ''|'#'*) continue ;; esac
    echo "== $cmd" | sed 's/[{]R[}]//g'
    # {R} is a right arrow, nothing closes an exponent or a denominator on its own
    printf '%s\n' "$cmd" | awk '{ n = split($0, p, "[{]R[}]"); for(i = 1; i <= n; i++) { if(i > 1) print "key:right"; if(p[i] != "") print "type:" p[i] } }' > args.txt
    set --
    while IFS= read -r a; do set -- "$@" "$a"; done < args.txt
    FLX_ANSWER=1 "$B" --png o.png "$@" key:enter 2>&1 | grep -aE '^(answer|message)' | tr -c '[:print:]\n' '?'
done < "$CMDS"
