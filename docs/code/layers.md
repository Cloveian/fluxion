# The layers

Ok so how the code stacks, bottom to top, and what each layer hands the one above it. the include rules are enforced by `tools/layers.py` (`make test` runs it), the file by file layout is in [structure](structure.md).

| layer | folder | what it is | includes |
| ----- | ------ | ---------- | -------- |
| engine | `src/engine/` | the math, C89, no I/O | itself |
| device | `src/device/` | the machine: screen, keys, store, power, clipboard | itself |
| display engine | `src/render/` | boxes, fonts, drawing through `screen.h` | render, `device/screen.h` (and the engine, in `ast_boxes.c` only) |
| editor | `src/editor/` | the input line as rows | engine, render |
| input | `src/input/` | keys and mouse turned into actions | engine, editor, `device/keys.h` |
| core | `src/core/` | the brain: history, commands, pages | engine, editor, `input/actions.h`, `render/chars.h` |
| shell | `src/shell/` | the calculator and desktop front-end | everything above |

## Engine

PineappleCAS plus the project's own `cas/` files, plain C89, no screen and no files. `ast.h` is the tree, `parser.h` text in, `export.c` text out, `cas/` the rest (simplify, solve, integrate, limit, the steps). the `engine/README.md` says which files are upstream's and what was changed in them.

## Device

Only `src/device/` may touch graphx, keypadc or SDL. the interfaces are small headers, `screen.h` (palette indexes and the drawing calls, and on the desktop a framebuffer of real pixels with a layout scale), `keys.h` (one code per key), `store.h` (named slots up to 8 letters), `power.h` and `clipboard.h`. each target gets a folder with the files that implement them: `ce/`, `nspire/`, `pc/`, `web/`.

The calculators and the web page are one fixed 320x240 (`SCREEN_W` / `SCREEN_H` are constants). the desktop build, `SCREEN_RESIZABLE`, makes them variables, the window can be any size and the framebuffer follows it (Ctrl + / - zoom it, F11 is fullscreen). drawing stays in layout pixels and the backend scales them, so nothing above `device/` knows the pixel density.

## Display engine

`layout.c` makes boxes with sizes and positions, no drawing. `ast_boxes.c` turns an engine tree into boxes and is the only file here that includes the engine. `draw.c` draws boxes and text through `screen.h`, with the bitmap fonts (`fonts.c`) on the calculators and DejaVu Sans outlines (`vtext.c`, `outline.c`) on the desktop. things that grow with their content (fraction bars, brackets, the root sign, the integral sign) are generated shapes, not font glyphs.

## Editor

The input line is a list of rows with templates and a cursor (`editor.c`), and it builds the engine's string or boxes from them. history keeps rows, not engine trees.

## Input

The app only sees actions (`actions.h`), never a key code. `input.h` is what it calls: `input_wait(ctx)` gives the next action with the modifiers applied (`a`), the key on its own (`plain`), or a pointer event. one of two files is linked: `keypad_input.c` (the calculators, the tests and the web page, the key tables are `bind_ce.c` / `bind_nspire.c`, `sticky.c` is [2nd] / [alpha] / [on]) or `pc_input.c` (the desktop's real keyboerd and mouse, typed text goes straight in).

## Core

No screen, no key, no pixel, no font. one `core` struct (the line, the status, which history entry is lit), `core_act` takes an action and says done, quit or "that one's the shell's", and `run.c` with `commands/` runs what was typed and pushes an answer model. what it needs from the machine comes in through `host.h` (store, clipboard, laying an answer out, the key column of the catalog), and `shell/host.c` is the one place that answers it. history entries are rows, the shell keeps the boxes drawn for them.

## Shell

Draws what the core holds and turns the screen's events into actions: the loop in `app.c`, `areas.c` for where things go, the pages, menus and popups, and on the desktop the menu bar, status strip, palette and button panel (see [desktop](desktop.md)). the calculator and the desktop are the same shell code, `input_desktop()` picks the layout at link time.

---
Back to [code](index.md)
