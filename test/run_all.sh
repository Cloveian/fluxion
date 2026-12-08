#!/bin/sh
# every check of make test at once, each in its own temp dir. a step that fails shows its diff after
# usage: sh test/run_all.sh (from make test, after the binaries are built)
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT

step() { # name, then the command. its output (a diff, or the test log) goes to $D/name
    n=$1; shift
    ( "$@" > "$D/$n" 2>&1 || echo FAILED >> "$D/$n" ) &
}
cmp() { # script, binary, expected
    sh "test/$1.sh" "$2" 2>&1 | diff - "test/$3.expected"
}

step pcas ./build-pc/fluxion test test/pcas.tests
step fluxion ./build-pc/fluxion test test/fluxion.tests
step masks ./build-pc/identity-masks
step layers python3 tools/layers.py
step keys cmp keys_pc_scenarios build-pc/keys-pc-test keys_pc
step answers cmp app_answers build-pc/fluxion-app app_answers
step steps cmp app_steps build-pc/fluxion-app app_steps
step typed cmp app_typed build-pc/fluxion-desktop app_typed
step paste cmp app_paste build-pc/fluxion-desktop app_paste
step funcs cmp app_funcs build-pc/fluxion-desktop app_funcs
step cache cmp app_cache build-pc/fluxion-desktop app_cache
step tmpl cmp editor_tmpl build-pc/editor-test editor_tmpl
step keypad cmp keypad build-pc/fluxion-desktop keypad
step desktop cmp desktop build-pc/fluxion-desktop desktop
step manual python3 tools/check_manual.py build-pc/fluxion-desktop
wait

bad=0
for f in "$D"/*; do
    if grep -q '^FAILED$' "$f"; then
        bad=1
        echo "== $(basename "$f") failed"
        grep -av '^FAILED$' "$f" | tail -40
    elif [ "$(basename "$f")" = pcas ] || [ "$(basename "$f")" = fluxion ]; then
        grep -a 'Passed:' "$f"
        grep -aq 'Failed: 0/' "$f" || { bad=1; echo "== $(basename "$f") failed"; grep -a 'Test failed' "$f" | head -20; }
    fi
done
[ $bad = 0 ] && echo "all checks passed"
exit $bad
