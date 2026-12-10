# Adding a command

A command is a word that goes in front of brackets (`inverse(2x+3)`). All of it lives in `src/core/`, the engine only gets asked for the maths, so the same code runs on the calculators, the PC window and the web page. This is the path one takes, with `inverse` as the example.

## 1. The catalog row

`core/catalog.c` has one `ITEM(...)` per thing you can type or pick: a label, the word, a kind (`ITEM_COMMAND`), the text that goes in the line (`"inverse($)"`, the `$` is where the cursor lands), how much of it works (`HAVE_YES`, `HAVE_PARTLY`), a short note and the help line. The catalog page, the palette, the menu folders and the typed-word lookup all read this table, so a row is what makes the command exist for the user. A row is also listed (`&it_inverse`) in the lists further down the same file, one per catalog page and folder (Algebra, Functions ...), and that is where it shows up.

## 2. Its usage

`core/usage.c` has the usage page shown on shift / alpha + right in the catalog (a command with no row shows its catalog help; the first line is the form, a `!` in front of a line makes it blue, the last one is an example). `bare_usage()` in `core/run.c` is what a command typed with empty brackets says.

## 3. Running it

`run.c` asks `commands_run` (`core/commands/commands.c`), a table of command name -> family run function. Each takes the command's name and the text between the brackets (cut at its top level commas by `args_read`, the other ways to write them are `args_forms`) and returns false when the name isn't one of theirs. A family is a file in `core/commands/`; a new command goes into the family it is nearest to and gets a row in that table, a new family gets its own file and its names in the table. The answer goes out as an answer model (`core/answer.h`, `ans_text`, `ans_row`, `ans_col`) pushed on the history with `push_ans`, never as a screen, so the shell lays it out for each screen. An error is `push_message("short words", ms)`.

## 4. The steps page (when it has one)

`show_steps()` in `run.c` is a chain of `if` branches, one per command or family, each asking the family if the command is its (`calc1_has`, `series_has`, `polyfn_has`, `applied_has`, the one-command ones are a plain `strcmp`). A new command in an existing family is its table row and nothing in `run.c`. Yours reads the command's text back out of the history (`ed_command_arg`) and calls something like `polyfn_work(cmd, src)`, which fills the prepared page (`work_prepare()`) with lines (`steps_expr`, `steps_eq`, `steps_rule` for the rule shown between two lines) and opens it (`work_open_prepared()`). The engine's own page makers (`steps_solve`, `steps_ineq`, `steps_expand`, `steps_limit`) hand back a page of their own, which goes onto yours with `steps_append`; they borrow the one spare page `work_scratch()` and a command doesn't add its own `static steps_t` (see the next section for why). The last line of a page has to be what the answer says.

## 5. The calculator's RAM

A `steps_t` is 4,958 bytes and the CE's bss region is nearly full, so every `static steps_t` has to be looked at against the linker map first (`bin-app/Fluxion.map`, the `.bss.` lines). `make ce` ends with a `[success]` line, check for that and not for a byte count, a failed link leaves the old file standing. The engine's own statics in `engine/cas/` can be live inside each other (a layer hands off to a solve that can hand off to a layer), so they can't simply share one page.

## 6. Tests

- `test/fluxion.tests`: `simplify; ...; answer` rows for what the engine answers, `steps; ...` rows for an engine page's lines (a `~` in front of a line is working under the line before it), `antideriv; f; x` rows for an integral checked by differentiating it.
- `test/app_steps.cmds` and `app_steps.expected`: one command a line through the real app, the page it opens as one line of text (`FLX_STEPS=1`). New commands with a page go in here.
- `tools/fuzz.py`: a mode that compares the answer with sympy's, for the families that have one (`python3 tools/fuzz.py 100 7 pos critical`).
- every example in the manual (`docs/manual/`) is run through the PC window by `tools/check_manual.py`.

`make test` runs all of them but the fuzz, then `make ce` and `make nspire` have to link.

---
Back to [code index](index.md)
