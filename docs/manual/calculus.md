# Calculus

Derivatives, integrals and the calc 1 commands all go in through the palette (Ctrl + K), and every example here is a test like the rest of the manual. a command's name, a space, then what goes in it: the palette puts the call in the line with your text inside it.

## Derivatives and integrals

`deriv` is the `d/dx` template and `integral` the integral sign, both with the letter already set to x. type the function and press Enter, there is no Right needed because the template's box is the only thing in the line after it.

| you type | you get |
| -------- | ------- |
| Ctrl + K, `deriv x^3*sin(x)`, Enter, Enter | `x³ cos(x) + 3x² sin(x)` |
| Ctrl + K, `integral x^2`, Enter, Enter | `x³/3 + C` |

<!-- flx: key:ctrl+k 'type:deriv x^3*sin(x)' key:enter key:enter => cos(X)X^(3)+3X^(2)sin(X) -->
<!-- flx: key:ctrl+k 'type:integral x^2' key:enter key:enter => ((X^(3))/(3))+C -->

An indefinite integral ends in `+ C`. with limits it is a number. by parts, u-substitution, partial fractions and trig substitution are all in there, and View > Steps under answer shows which one it used.

## Limits

`limit` is a template with boxes for the function, the letter and the point it goes to. Tab moves from box to box in that order, so after the function a Tab lands on the x and another on the point. `inf` is infinity, and a `1` or `-1` as a last argument gives a limit from one side.

| you type | you get |
| -------- | ------- |
| Ctrl + K, `limit sin(x)/x`, Enter, Tab, Tab, `0`, Enter | `1` |

<!-- flx: key:ctrl+k 'type:limit sin(x)/x' key:enter key:tab key:tab type:0 key:enter => 1 -->

l'Hôpital, conjgates, squeezes and the limits at infinity of rational functions are done for you, and the steps page says which one.

## Tangent lines, Taylor polynomials, critical points

`tangent(f, x = a)` gives the line, `taylor(f, x = a, n)` the polynomial of order n, `critical(f)` where the slope is zero and `extrema(f)` says which of those are a max and which a min.

| you type | you get |
| -------- | ------- |
| Ctrl + K, `tangent x^2,x=3`, Enter, Right, Enter | `y = 6x - 9` |
| Ctrl + K, `taylor sin(x),x=0,5`, Enter, Right, Enter | `x⁵/120 - x³/6 + x` |
| Ctrl + K, `critical x^3-3*x`, Enter, Right, Enter | `x = -1, 1` |
| Ctrl + K, `extrema x^3-3*x`, Enter, Right, Enter | `max (-1, 2)` and `min (1, -2)` |

<!-- flx: key:ctrl+k 'type:tangent x^2,x=3' key:enter key:right key:enter => Y =6X_9 -->
<!-- flx: key:ctrl+k 'type:taylor sin(x),x=0,5' key:enter key:right key:enter => ((X^(5))/(120))_((X^(3))/(6))+X -->
<!-- flx: key:ctrl+k 'type:critical x^3-3*x' key:enter key:right key:enter => X=-1,1 -->
<!-- flx: key:ctrl+k 'type:extrema x^3-3*x' key:enter key:right key:enter => max(-1,2) | min(1,-2) -->

each of these has a steps page too: Tools > show steps (or Steps under answer) writes the *dih*rivative, the zeros and the sign check out line by line.

---
Back to [manual index](index.md)
