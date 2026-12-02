# The editor's templates

the input line is a tree: a row is a list of items, an item is a character or a template, and a template has slots that are rows again (`src/editor/editor.c`). fraction, power, root and brackets have one or two slots and are plain enum kinds. everything with more than two slots is one kind, `ED_TMPL`, and the name says which: **integral**, **limit**, **sum**, **product**, **derivat** (d/dx at a point) and **ncr** (the binomial).

a power typed right after a function name is written the textbook way, sin^4(x) is (sin(x))^4 and sin^-1(x) is asin(x) (`fn_powers` in editor.c rewrites the engine text, ln and log keep their -1). the rows themselves stay as typed, only what the parser gets changes.

## the table

`tmpls[]` in editor.c is the whole definition of a template, one row each:

| column | what it's for |
| ------ | ------------- |
| name, slots | which one it is and how many rows it has (up to 4, `slot[4]` in the node) |
| main | the slot a selection goes into when you pick the template with something selected, and what's kept when you backspace the template away |
| enter | where the cursor lands, the body for every one but the binomial (so an antiderivative is two keys) |
| var_slot, var | the slot that starts out as a letter (the `x` of dx, the `k` of a sum) |
| call | the order the arguments of `integral(f,x,a,b)` go in, for pasting a call as the template |

Tab goes to the next box in the order they get filled (`call` order: body, the letter, then the limits, `ed_tab`) and out of the template after the last one, Shift+Tab goes back and out in front. the letter's box comes up selected, so typing another letter replaces the x and tabbing on keeps it. a comma is only a comma now. the boxes of the template the cursor is in are outlined (`BOX_FIELD`, the one with the cursor bright, only on the live line). the slot order is the order the right arrow walks them: integral is lower limit, upper limit, body, dx. up and down jump between the stacked ones (`tmpl_vertical`), so from the body of an integral `down` is the lower limit and `up` the upper one.

## the three places a template has to be known

- **drawn** (`lay_tmpl`): it builds the same boxes the engine's answers do, so the editor and the history look alike (an integral sign as tall as its body, a sigma with its limits, `lim` with x -> a under it, the binomial as a fraction with no bar)
- **sent to the engine** (`put_tmpl`): integral, limit and d/dx become `integral(...)`, `limit(...)`, `deriv(...)`. an integral with both limits empty is the antiderivative. sum and product are commands, not engine functions, so a lone sigma on the line is run as `sum(f,k,a,b)` (`ed_command_arg`) and inside anything else it says so
- **saved** (the history file): the kind byte and the name, the same as a function

## answers go back in as templates

`ed_from_box` turns an answer's boxes back into editor rows so the history can be browsed and pasted. a box with the shape of an integral, a limit or a sum comes back as the template (`limit_from`, the BOX_INTEGRAL and BOX_SUM cases), so an answer like `lim n->inf sum ...` from `tosum(` is a real sigma you can click into, not text.

## pasting

`paste_command` (app.c) splits a pasted `integral(f,x,a,b)`, `limit(f,x,a)`, `sum(f,k,a,b)` or `product(...)` at its commas and `ed_insert_call` puts the pieces in the slots by that `call` order. anything with a relation in it (`0<=x<=3`) stays typed out, and the forms rewrite (see commands.md) takes it from their.

## what a text keyboard does

`ed_typed_char` is only used when a character came from typing (the action's `m` is 1, set in `pc_input.c`, no calculator key ever sets it). a `-` after an operator, `(`, a comma, `=` or at the start is a negate, and an operator, comma or `)` typed in a finished exponent or a fraction's denominator steps out of it first (one level at a time, so `x^2/3^2+1` and `2^-1+1` do what they say). a typed `/` is the fraction template too (`A_CHAR` in `app.c`, the keypad's divide key has `m` 0 and stays a plain `/`), and `1/-2` keeps its negative sign. `<` then `=` is one `<=` sign.

## adding one

a row in `tmpls[]`, an enum of its slots, a case in `put_tmpl`, `lay_tmpl` and (if it stacks) `tmpl_vertical`, the menu item in catalog.c with the engine string app.c's `pick_into` maps to it. `test/editor_tmpl.sh` has the scenarios (type into it, move around, save and load, what the engine gets), add a row there.

---
Back to [code](index.md)
