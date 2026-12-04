#!/bin/sh
# the desktop's menu bar (Alt+F E V H and F10 open it, clicks on its names and rows too) and what its entries do, 640x400 layout pixels so the rows land where the clicks say
# usage: sh test/desktop.sh build-pc/fluxion-desktop > out, make test diffs it with test/desktop.expected
B=$(realpath "$1")
D=$(mktemp -d) || exit 1
trap 'rm -rf "$D"' EXIT
cd "$D" || exit 1
SIZE=640x400
# fresh dir each, history and the panel's state are kept where it runs
run() { echo "== $*"; (cd "$(mktemp -d -p "$D")" && FLX_ANSWER=1 "$B" --png o.png --size $SIZE "$@" 2>&1) | grep -aE '^(answer|message)'; }

# Edit by keys: select all, cut, paste, enter (Undo is the first row, the line under it is skipped)
run type:2+3 key:alt+e key:down key:down key:down key:down key:down key:enter key:alt+e key:down key:down key:enter key:alt+e key:down key:down key:down key:down key:enter key:enter
# the same by clicks on the name and the rows
run type:4*5 click:63,9 click:60,134 click:63,9 click:60,77 click:63,9 click:60,115 key:enter
# Esc shuts the menu, so enter runs the line instead of picking Undo
run type:2+3 key:alt+e key:esc key:enter
# F10 opens the first menu, again shuts it
run key:f10 key:f10 type:6*7 key:enter
# Decimal answer in the View menu
run type:1/3 key:enter key:alt+v key:down key:down key:down key:down key:down key:down key:enter
# the keypad switch in View: off, a click where the panel was hits nothing, on again
run key:alt+v key:enter click:33,335 type:5 key:enter
# Quit in File, nothing after it runs
run type:1+1 key:enter key:alt+f key:down key:down key:enter type:2+2 key:enter
# Right goes along the bar into the folders, a click on a name opens it and a click elsewhere shuts it
run key:alt+e key:right key:right key:esc type:8-3 key:enter
run click:190,9 click:320,200 type:9-3 key:enter
# the palette (Ctrl+K): a constant, a command, Esc, a menu entry by its name with a space in the search, a click outside it
run key:ctrl+k type:pi key:enter type:*2 key:enter
run key:ctrl+k type:expand key:enter 'type:(x+1)*(x+2)' key:right key:enter
run key:ctrl+k type:discriminant key:enter 'type:12*x*x-36*x+c' key:right key:enter
run key:ctrl+k key:esc type:3+5 key:enter
run type:7+8 key:ctrl+k 'type:edit: sel' key:enter key:ctrl+k 'type:edit: cut' key:enter key:ctrl+k 'type:edit: paste' key:enter key:enter
run type:2+2 key:ctrl+k click:400,300 key:enter
# a command's word then what goes in it: the command and the text land in the line together
run key:ctrl+k 'type:expand (x+1)*(x+2)' key:enter key:right key:enter
run key:ctrl+k 'type:factor x^2+3*x+2' key:enter key:right key:enter
# a click on a row of a list page lights it, the second one does it (factor in the catalog)
run key:ctrl+shift+k click:60,60 click:60,60 'type:(x+1)*(x+2)' key:right key:enter
# undo and redo (Ctrl+Y, Ctrl+Shift+Z, and Redo under Edit): a redo with nothing to redo does nothing, a new edit ends what could be redone
run type:2+3 key:ctrl+z key:ctrl+y key:enter
run type:2+3 key:ctrl+z key:ctrl+shift+z key:ctrl+shift+z key:enter
run type:2+3 key:ctrl+z type:7 key:ctrl+y key:enter
run type:2+3 key:ctrl+z key:alt+e key:down key:enter key:enter
# Shift+Home and Shift+End select to the ends of the row, from where the cursor was
run type:2+3 key:shift+home key:bs type:7 key:enter
run type:2+3 key:home key:shift+end key:bs type:5 key:enter
run type:2+3 key:left key:shift+home key:bs type:9 key:enter
# right click on the input line: select all, cut, paste (the line under Paste is skipped), then the line runs
run type:7+8 rclick:100,285 key:down key:down key:down key:enter rclick:100,285 key:enter rclick:100,285 key:down key:down key:enter key:enter
# right click on a history entry lights it, Use in line brings it back and enter runs it again
run type:7+8 key:enter rclick:30,245 key:down key:enter key:enter
# Copy there and Paste on the line
run type:7+8 key:enter rclick:30,245 key:enter rclick:100,285 key:down key:down key:enter key:enter
# a left click elsewhere closes it, Esc too
run type:2+2 rclick:100,285 click:300,100 key:enter
run type:3+3 rclick:100,285 key:esc key:enter
# the underlined letter picks a row: select all, cut, paste in Edit (and Copy is O, C went to Cut), Decimal answer in View. key:up between cuz alt+letter makes the script skip the text after it
run type:2+3 key:alt+e key:up type:s key:alt+e key:up type:c key:alt+e key:up type:p key:enter
run type:1/4 key:enter key:alt+v key:up type:d
# steps under an answer, from View and from the right click on an entry, shown and taken away again, and a line after them still works. the lines themselves are checked in a render
run key:ctrl+k 'type:factor x^2+5*x+6' key:enter key:right key:enter key:alt+v key:up type:s key:alt+v key:up type:s type:1+1 key:enter
run type:2+3 key:enter rclick:30,245 type:s type:4+4 key:enter
# the bar under a page: File, Edit, View and Help work and an entry shuts the page first, the folders don't (Alt+E then Right skips them)
run key:ctrl+shift+k key:alt+e key:up type:s type:3+3 key:enter
run key:f6 key:alt+f key:down key:enter key:esc type:2+2 key:enter
run key:ctrl+shift+k key:alt+v key:right key:right key:esc key:esc type:4+4 key:enter
# typed signs past ASCII: times, minus, pi, a square, a root, less or equal
run 'type:2×(7−4)' key:enter
run 'type:2π' key:enter
run 'type:3²' key:enter
run 'type:√' 'type:16' key:right key:enter
run 'type:1≤2' key:enter
# the panel's switch is kept for the next run in that folder: off in one, the click that would hit a button hits nothing in the next
echo "== kept"
(cd "$(mktemp -d -p "$D")" && "$B" --png o.png --size 640x400 key:f8 >/dev/null 2>&1; FLX_ANSWER=1 "$B" --png o.png --size 640x400 click:33,335 type:5 key:enter 2>&1) | grep -aE '^(answer|message)'
# a narrow window folds the five folders into one Menu name that lists them: Algebra, its first row (expand)
SIZE=320x240
run click:165,9 type:1 key:enter 'type:(x+1)*(x+2)' key:right key:enter
