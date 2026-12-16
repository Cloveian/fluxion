#!/bin/sh
# every check of make test at once, each in its own temp dir. a step that fails shows its diff after
# usage: sh test/run_all.sh (from make test, after the binaries are built)
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT

step() { # name, then the command. its output (a diff, or the test log) goes to $D/name
    n=$1; shift
    ( "$@" > "$D/$n" 2>&1 || echo FAILED >> "$D/$n" ) &
}
# NO="volume tangent" (build without those commands): rows naming them dropped from .cmds and .expected, cmp checks and manual skipped, answers compared without case
NOPAT=$(echo "$NO" | tr -s ' ' '|' | sed 's/^|//; s/|$//')
case " $NO " in *" steps "*) NOSTEPS=1 ;; esac # no steps pages either, the steps; rows and app_steps go
lines() { # script, binary: a process per line of its .cmds file
    c="test/$1.cmds" e="test/$1.expected"
    if [ -n "$NOPAT" ]; then
        c="$D/$1.cmds"; e="$D/$1.expected"
        grep -aEv "(^|[^a-z_])($NOPAT)([^a-z_]|$)" "test/$1.cmds" > "$c"
        awk -v pat="(^|[^a-z_])($NOPAT)([^a-z_]|$)" '/^== / { skip = ($0 ~ pat) } !skip' "test/$1.expected" > "$e"
    fi
    sh test/par.sh "test/$1.sh" "$2" "$c" 2>&1 | diff ${NOPAT:+-i} - "$e" # -i, a left out word's label (sum =) comes out in capitals
}
cmp() { # script, binary, expected
    [ -n "$NOPAT" ] && return 0
    sh "test/$1.sh" "$2" 2>&1 | diff - "test/$3.expected"
}

# fluxion.tests is most of the wall time and one process, so it goes out in 60 line pieces over every core. a piece starts with blank
# lines up to its place so the line numbers in a failure are the file's. the declare; rows at the end need each other, so they stay one piece
par_fluxion() {
    mkdir "$D/ch" || return 1
    fd=$(grep -n '^declare;' test/fluxion.tests | head -1 | cut -d: -f1)
    awk -v fd="${fd:-999999}" -v dir="$D/ch" -v nosteps="$NOSTEPS" -v nopat="$NOPAT" '{
        c = NR < fd ? int((NR - 1) / 60) : 9999
        f = sprintf("%s/c%04d", dir, c)
        if(!(c in seen)) { seen[c] = 1; for(i = 1; i < NR; i++) print "" > f }
        if($0 ~ /^#only /) skip = nopat != "" && $2 ~ "^(" nopat ")$" # rows under "#only name" go when name is left out, till a blank or comment
        else if($0 ~ /^#/ || $0 == "") skip = 0
        print (skip || (nosteps != "" && $0 ~ /^steps;/)) ? "" : $0 > f
    }' test/fluxion.tests
    ls "$D"/ch/c???? | xargs -P "$(nproc)" -I{} sh -c './build-pc/fluxion test {} > {}.log 2>&1'
    cat "$D"/ch/*.log | awk '
        /^Passed:/ { split($2, a, "/"); p += a[1]; split($4, b, "/"); f += b[1]; t += a[2] }
        /Test failed|gave/ { print }
        END { printf "Passed: %d/%d, Failed: %d/%d\n", p, t, f, t; exit f > 0 }'
}

step pcas ./build-pc/fluxion test test/pcas.tests
step fluxion par_fluxion
step masks ./build-pc/identity-masks
step oom sh test/oom_sweep.sh build-pc/fluxion
step layers python3 tools/layers.py
step keys cmp keys_pc_scenarios build-pc/keys-pc-test keys_pc
step answers lines app_answers build-pc/fluxion-app
[ -z "$NOSTEPS" ] && step steps lines app_steps build-pc/fluxion-app
step typed lines app_typed build-pc/fluxion-desktop
step paste cmp app_paste build-pc/fluxion-desktop app_paste
step funcs lines app_funcs build-pc/fluxion-desktop
step cache cmp app_cache build-pc/fluxion-desktop app_cache
step tmpl cmp editor_tmpl build-pc/editor-test editor_tmpl
step keypad cmp keypad build-pc/fluxion-desktop keypad
step desktop cmp desktop build-pc/fluxion-desktop desktop
[ -z "$NOPAT" ] && step manual python3 tools/check_manual.py build-pc/fluxion-desktop
wait

bad=0
for f in "$D"/*; do
    [ -f "$f" ] || continue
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
