# Commands: the ways to write them

every command is positional underneath (`riemann(f, a, b, n, side, x)`), and the command code only ever sees that. the other ways to write it are rewritten into it before the command looks at anything, in `src/core/args.c`.

## the forms

| you type | the command gets |
| -------- | ---------------- |
| `a <= x <= b` (also `<`, `>=`, backwards) | `a, b` and the letter x on the end |
| `x = a` | `a` and the letter x on the end |
| `(x1, y1), (x2, y2)` | `x1, y1, x2, y2` |
| `initial(g, f(a) = A)` or `(a, A)` | `g, 1, a, A` (two conditions is `g, 2, a, A, b, B`) |
| `integral(f, a <= x <= b)`, `limit(f, x = a)` | `integral(f, x, a, b)`, `limit(f, x, a)` |
| side `left`, `middle`, `right` | `-1`, `0`, `1` |

`args_forms` does the first two on the pieces `args_split` cut (`var_at` says where the letter goes, the end for most commands and second for sum), `args_tuples` the third, `args_calls` the integral and limit calls on the whole line before it's parsed. a form that doesn't fit says why (`a<=x<=b, 1 letter`, `letters differ`), not the usage line.

the `=` is let through for the commands that take it (`takes_equals` in app.c), a `<` followed by `=` typed on a keyboard is already one sign by the time it gets here (see templates.md).

## usage lines and the catalog

a command's usage line is one form, short, in one notation: `[,x]` optional with its comma inside, `a|b` a choice, `...` repeats. it's in the command's own table (`cmds[]` in applied.c, calc1.c and so on). a command with nothing in its brackets says it (`bare_usage` in app.c for the ones whose files don't).

the catalog's shift / alpha + right opens a usage page (left and right switch the catalog's pages): `usage.c` has a table of them by catalog word, a line of the usage, blue lines (`!`) for the other ways, what it does and an example, each typeset by `mathtext.c` (powers, fractions, `int`, `<=` and `->` signs) and shown by the steps page's scrolling (`work_open_doc`). a command with no table row shows its catalog help.

plain text on screen (messages, the status line, the catalog help) goes through `mathtext_glyphs` so `<=`, `>=`, `!=`, `->`, `pi` and `inf` are the real signs.

## checking them

`test/app_answers.cmds` has every form next to the positional one it has to equal, `test/app_typed.cmds` types them on the desktop keyboard (where `^`, `-` and `<=` take their own path), `test/app_steps.cmds` has the steps pages. a new form is a row in each.

---
Back to [code](index.md)
