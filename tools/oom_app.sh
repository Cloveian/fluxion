#!/bin/sh
# fails the nth allocation (PCAS_FAIL_ALLOC) in the app for every command of the app test .cmds files, a crash or hang is printed with its n
# usage: sh tools/oom_app.sh [first [last [step]]]   (defaults 1 300 1, about 90k runs and 2 minutes, make pc first)
# for one: PCAS_FAIL_ALLOC=n FLX_ANSWER=1 build-pc/fluxion-app --png o.png --scale 1 "clip:cmd" on+v enter, under gdb
FIRST=${1:-1}; LAST=${2:-300}; STEP=${3:-1}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT

cat "$ROOT"/test/app_answers.cmds "$ROOT"/test/app_steps.cmds "$ROOT"/test/app_funcs.cmds | grep -v '^#' | grep -v '^$' | sort -u > "$D/cmds"
# one.sh: command, n
cat > "$D/one.sh" <<'E'
#!/bin/sh
d=$(mktemp -d); cd "$d" || exit 1
PCAS_FAIL_ALLOC=$2 FLX_ANSWER=1 timeout 30 "$APP" --png o.png --scale 1 "clip:$1" "on+v" enter >/dev/null 2>&1
rc=$?
[ $rc -ge 124 ] && [ $rc -le 159 ] && echo "n=$2 rc=$rc :: $1"
cd /; rm -rf "$d"
E
export APP="$ROOT/build-pc/fluxion-app"
awk -v a="$FIRST" -v b="$LAST" -v s="$STEP" '{for(n=a;n<=b;n+=s) printf "%d\t%s\n", n, $0}' "$D/cmds" > "$D/jobs"
xargs -d '\n' -P "$(nproc)" -a "$D/jobs" -I{} sh -c 'sh "$0" "$(printf "%s" "$1" | cut -f2-)" "$(printf "%s" "$1" | cut -f1)"' "$D/one.sh" {} > "$D/bad" 2>/dev/null
sort -t= -k2 -n "$D/bad"
[ ! -s "$D/bad" ]
