# Getting started on the PC

This is the first page of the manual, for the desktop window (`make run`, or `fluxion-desktop` from the Linux tarball). every example on it is also a test: `tools/check_manual.py` plays the keys of each one through the app and checks the answer, `make test` runs it, so if a page says something the app doesn't do, the build is red.

## Your first answer

Click the window or just start typing, there's nothing to open first. the line at the bottom is the input, answers go on the right of the history above it. type `7+8` and press Enter, then `*2` and Enter: an operator on an empty line works on the last answer (`ans`), like on the TI.

| you type | you get |
| -------- | ------- |
| `7+8` Enter, `*2` Enter | `15`, then `30` |

<!-- flx: type:7+8 key:enter type:*2 key:enter => 15 | 30 -->

## Fractions and powers

The editor is 2D, so `/` makes a stacked fraction and `^` an exponent, and both grab what you type next until you leave them with the Right arrow. that is the one thing to get used to: `2/3+1/4` typed straight through is 2 over (3 + 1/4), not two thirds plus a quarter.

| you type | you get |
| -------- | ------- |
| `2/3` Right `+1/4` Enter | `11/12` |
| `3^2` Right `+sqrt(50)` Enter | `5√2 + 9` |

<!-- flx: type:2/3 key:right type:+1/4 key:enter => ((11)/(12)) -->
<!-- flx: type:3^2 key:right type:+sqrt(50) key:enter => 5sqrt(2)+9 -->

roots come out simplified, exact, never a decimal unless you ask for one (see below).

## Commands and the palette

Ctrl + K opens the command palette. type a few letters of what you want (`so`, `exp`, `int`) and Enter puts it in the line with its brackets, ready for what goes inside. if you type the command's name, a space, and what goes in it, the palette does both: `expand (x+1)^3` gives you `expand((x+1)^3)` in the line. press Right to step out of the exponent and Enter to run it.

| you type | you get |
| -------- | ------- |
| Ctrl + K, `expand (x+1)^3`, Enter, Right, Enter | `x³ + 3x² + 3x + 1` |
| Ctrl + K, `factor x^3-1`, Enter, Right, Enter | `(x - 1)(x² + x + 1)` |

<!-- flx: key:ctrl+k 'type:expand (x+1)^3' key:enter key:right key:enter => X^(3)+3X^(2)+3X+1 -->
<!-- flx: key:ctrl+k 'type:factor x^3-1' key:enter key:right key:enter => (X_1)(X^(2)+X+1) -->

the menu bar has the same commands in folders (Algebra, Calculus, Functions, Templates, Tools), and Ctrl + Shift + K is the whole catalog as a page, with what each one does and an example.

## Solving

`solve(` takes an equation and the letter (it guesses the letter when there is only one). it does inequalities, complex roots, and equations with other letters in them, where it solves for the one you name.

| you type | you get |
| -------- | ------- |
| Ctrl + K, `solve x^2-5*x+6=0,x`, Enter, Right, Enter | `x = 2, 3` |
| Ctrl + K, `solve x^2+2*x+5=0,x`, Enter, Right, Enter | `x = -1 ± 2i` |
| Ctrl + K, `solve 2*x+3*y=12,x`, Enter, Right, Enter | `x = (-3y + 12)/2` |
| Ctrl + K, `solve x^2-4<0,x`, Enter, Right, Enter | `-2 < x < 2` |

<!-- flx: key:ctrl+k 'type:solve x^2-5*x+6=0,x' key:enter key:right key:enter => X=2,3 -->
<!-- flx: key:ctrl+k 'type:solve x^2+2*x+5=0,x' key:enter key:right key:enter => X=-1_2i,-1+2i -->
<!-- flx: key:ctrl+k 'type:solve 2*x+3*y=12,x' key:enter key:right key:enter => X=((-3Y+12)/(2)) -->
<!-- flx: key:ctrl+k 'type:solve x^2-4<0,x' key:enter key:right key:enter => -2<X<2 -->

## Answer forms

An answer comes out as one fraction. View > Decimal answer (or Shift + Enter) gives the decimal of the last one, Ctrl + Enter cycles the exact forms (expanded, factored, as one fraction).

| you type | you get |
| -------- | ------- |
| `1/3` Enter, then View > Decimal answer | `1/3`, then `0.333333` |

<!-- flx: type:1/3 key:enter key:alt+v key:up type:d => ((1)/(3)) | 0.333333 -->

## Show the work

View > Steps under answer, or right click an entry in the history and pick Steps: the steps of that answer, written out the way you would on paper, go right under it. the same thing as a page of its own is Tools > show steps (F5 to open Tools, it is the first row). steps are there for equations, *dih*rivatives, limits, integrals and most of the calc commands, and when a line has working under it, it can be folded.

## Keys worth knowing

| key | what it does |
| --- | ------------ |
| Alt + F / E / V / H, F10 | open a menu of the bar, Left / Right move along it, the underlined letter picks a row |
| Ctrl + K | the command palette |
| Right click | cut, copy, paste on the line, copy or reuse an entry of the history |
| Ctrl + Z, Ctrl + Y | undo and redo |
| Ctrl + + / - / 0, F11 | zoom the window, full screen (both are remembered) |
| F8 | the panel of buttons under the input (π, templates, the digits for the mouse) on or off |

---
Back to [manual index](index.md)
