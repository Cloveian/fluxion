#!/bin/sh
# plain text from the clipboard (another Fluxion, a page, a text file) pasted and run, FLX_ANSWER's lines for it, then the same text pasted and copied again (FLX_CLIP, what the clipboard gets), one text per line in test/app_paste.cmds
# usage: sh test/app_paste.sh build-pc/fluxion-desktop > out, make test diffs it with test/app_paste.expected
B=$(realpath "$1")
CMDS=$(realpath "$(dirname "$0")/app_paste.cmds")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
while IFS= read -r cmd; do
    case $cmd in ''|'#'*) continue ;; esac
    echo "== $cmd"
    FLX_ANSWER=1 "$B" --png o.png "clip:$cmd" key:ctrl+v key:enter 2>&1 | grep -aE '^(answer|message)' | tr -c '[:print:]\n' '?'
    FLX_CLIP=1 "$B" --png o.png "clip:$cmd" key:ctrl+v key:ctrl+a key:ctrl+c 2>&1 | grep -aE '^clip' | sed -n 2p | tr -c '[:print:]\n' '?'
done < "$CMDS"
