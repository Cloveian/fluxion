# The awkward bits

Things that surprise people the first day. Each one has a way out, and each example here is a test.

## Fractions and powers grab what comes next

A `/` or a `^` opens a box, and the box keeps taking what you type until you press Right. So `2/3+1/4` is two over (three plus a quarter), and `x^2*x^3` is x to the power of 2x³. Its how a 2D editor has to work (it cant know where you meant to stop), and the fix is one key. *Yippee.*

| you type | you get |
| -------- | ------- |
| `2/3+1/4` Enter | `8/13` |
| `2/3` Right `+1/4` Enter | `11/12` |
| `x^2*x^3` Enter | `x^(2x³)` |
| `x^2` Right `*x^3` Enter | `x⁵` |

<!-- flx: type:2/3+1/4 key:enter => ((8)/(13)) -->
<!-- flx: type:2/3 key:right type:+1/4 key:enter => ((11)/(12)) -->
<!-- flx: type:x^2*x^3 key:enter => X^(2X^(3)) -->
<!-- flx: type:x^2 key:right type:*x^3 key:enter => X^(5) -->

The ghost closing bracket that shows up after `(` works the same way, Right steps over it.

## Letters

Any letter is a variable and stays one, `x+x+y` is `2x + y`. Multiplying by putting things next to each other works (`2x(x+1)`, `(x+1)(x-1)`), and `e`, `i`, `π` and `θ` are the constants unless you put them in a name.

| you type | you get |
| -------- | ------- |
| `x+x+y` Enter | `2x + y` |
| `2x(x+1)` Enter | `2x² + 2x` |
| `(x+1)(x-1)` Enter | `x² - 1` |

<!-- flx: type:x+x+y key:enter => 2X+Y -->
<!-- flx: type:2x(x+1) key:enter => 2X^(2)+2X -->
<!-- flx: type:(x+1)(x-1) key:enter => X^(2)_1 -->

## Exact, not decimal

Roots, fractions and π stay exact, and they simplify: `sqrt(8)*sqrt(2)` is `4`. A decimal is one key away (Shift + Enter, or View > Decimal answer).

<!-- flx: type:sqrt(8)*sqrt(2) key:enter => 4 -->

## Degrees

Trig functions take radians until you change it. F7 opens the mode page, Enter on the first row (angle) flips it to degrees, Esc goes back. After that `sin(30)` is `1/2`, and before it, it stays `sin(30)` because 30 radians has no nice exact value.

| you type | you get |
| -------- | ------- |
| `sin(30)` Enter | `sin(30)` |
| F7, Enter, Esc, then `sin(30)` Enter | `1/2` |

<!-- flx: type:sin(30) key:enter => sin(30) -->
<!-- flx: key:f7 key:enter key:esc type:sin(30) key:enter => ((1)/(2)) -->

The setting is remembered for the next time you open it.

---
Back to [manual index](index.md)
