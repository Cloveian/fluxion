# The desktop front-end

`fluxion-desktop` is the second consumer of the core (the calculator's shell is the first). it is the same `src/shell/` code, the difference is picked at link time by which input file goes in: `src/input/pc_input.c` (the desktop's own keyboard and mouse) or `keypad_input.c` (what the calculator, the tests and the web page use). `input_desktop()` says which, the shell reads it once in `areas_init` into `on_desktop`, and on every other target that is a `#define on_desktop false` so the compiler drops the branches (the desktop-only files are `#ifdef SCREEN_RESIZABLE` with `static inline` stubs in their headers, same as `keypad.c`).

## Layout

Top to bottom: menu bar, history, input line, the button panel, status strip. `areas.c` sizes them (the calculator's top bar and soft-key rows are what the menu bar and the strip replace), and nothing draws outside its area.

| area | file | what's in it |
| ---- | ---- | ------------ |
| `areas.top` | `menubar.c` | File, Edit, View, the five folders, Help. when all nine names don't fit the five folders fold into one "Menu" |
| `areas.body` | `app.c`, `history_view.c`, `stepsview.c` | the history, the input line under it |
| `areas.pad` | `keypad.c` | tabs and buttons for what a keyboard hasn't got (π, templates, the digits tab for the mouse), hidden under a page |
| `areas.keys` | `statusbar.c` | the message or a hint, the answer form, the angle, the working dot. under a page it is the page's F1 to F5 as buttons |

Pages (catalog, variables, settings, the steps page) cover the history, the panel goes with it and only File, Edit, View and Help stay on the bar (the five folders are dimmed, they would type into a line that isn't showing). picking an entry closes the page first and then does what it does. a page's rows take clicks: the first lights a row, the second does it (`A_PICK`).

## From a click to an action

The shell only handles actions (`input/actions.h`), a mouse click is one too. `pointer_action` in `app.c` turns a left click into an action in a fixed order: the palette, the menu bar, the folder menu, a popup, the panel, a page row, then the history or the input line. a right click (`input_t.right`) skips all that and opens a dropdown at the pointer (`right_click` in `app.c`: Cut, Copy, Paste, Select all over the line, Copy, Use in line and Steps over an entry, which is lit first with `A_HIST_POINT` and `m` 1 so it never enters).

Actions that only the shell can do come back from the core as `CORE_SHELL` (`A_MENUBAR`, `A_ZOOM`, `A_FULLSCREEN`, `A_PALETTE`, `A_STEPS_VIEW`, `A_TEXT`) and the switch in `handle()` does them. `A_TEXT` is the palette's arguments going in like a paste (`paste_plain`), it lives in the shell and not in `core/edit.c` because the calculator app paid 958 bytes for the call.

## The pieces

- `menubar.c`: the four own menus are tables of `entry_t` (label, action, key text, an `on` function for a switch). the folders hang from the bar through `menu.c`, which anchors at `menubar_x`. the right click's two dropdowns are rows 4 and 5 of the same table, anchored at the click. each row gets a mnemonic, the first letter of its label that no row above took (`mnemonic()`), underlined, and typing it picks the row. the key text comes out of the shortcut table (`input_binding`), so it can't drift from what the key does.
- `palette.c`: Ctrl + K. a query over the catalog (name, label, help) and the menu entries (`menubar_entry`), ranked by where the first word hits. when the first word is exactly a command's name, what follows it is the command's arguments: Enter puts the command in and then `A_TEXT` with the rest (`expand (x+1)^2`).
- `statusbar.c`: a message when there is one, the Ctrl + K hint otherwise, and the engine's busy dot and its Esc hint (`topbar_dot` is the one drawing routine for the dot, the calculator's top bar calls it too).
- `stepsview.c`: View > Steps under answer. `show_steps()` opens the steps page as usual, `work_take()` hands its showing lines (boxes) over and closes it, and `app.c` draws them under the entry's answer with the entry's height counting them (`entry_h`). one entry at a time, and they go when the entry does (`stepsview_check` each frame).
- `keypad.c`: the panel. on / off and the tab are kept in the `FLXPAD` store slot.
- `hover.c`: a frame registers its hover rects and the loop redraws only when the set under the mouse changed, so a mouse move over empty space costs nothing.

## Typed text

The desktop sends what you type, not key codes: `EV_TEXT` carries a UTF-8 character. ASCII goes through `char_action` (the math signs become the editor's own codes, `^` opens an exponent that stays open until Right). a non-ASCII sign goes through `sign_action` in `pc_input.c`: `π θ ∞ ≤ ≥ ≠ × · ÷ − ± ° √ ² ³` become the key that makes them. a Linux layout or compose key can type any of these. pasted text has its own table (`paste_norm` in `core/paste.c`).

## What is remembered

Store slots, one file each in `build-pc/store/` (the folder the program runs from): `FLXZOOM` the zoom, `FLXWIN` the window size, `FLXPAD` the panel, and the history and settings as before.

## Testing

`test/desktop.sh` drives all of it with scripted events (`key:alt+e`, `click:x,y`, `rclick:x,y`, `type:...`, one fresh folder per case) at 640x400 layout pixels so the rows land where the clicks say, and `make test` diffs the answers with `test/desktop.expected`. `tools/uikeys.py` has the same tokens for `tools/uifuzz.py`. what is on screen (the menus, the steps lines) is checked by rendering: `fluxion-desktop --png o.png --size 900x600 tokens...`.

---
Back to [code index](index.md)
