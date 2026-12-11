# Feature roadmap

## foundation thingys

- [x] Storage strategy.
- [x] Names. multi-letter vars and typeable functions.

## on foundations thingies

- [x] Persistent(ish) history. Store history in ram so it survives closing the app
- [x] Variable saving + a page to view/delete.

## engine meths

- [x] cot / sec / csc.
- [x] Multi-var solve, (pulling one var out)
- [x] Systems solving
- [x] Solving trig equations.
- [x] Holes & asymptotes. zeros of the denominator.
- [x] Better "normal" math handling. (a sweep 10-16, todo.tests has whats left)

## polish

- [x] Lock icons. (for mod keys)
- [x] Clear the screen. `[on][clear]` 
- [x] Modifier taps while meth is processing
- [x] 'Soft' key menus in math print.
- [x] Screen off. auto after sitting idle, and `[2nd][alpha][on]` does it by hand
- [x] Mode menu. degrees / radians, simplify mode... etc.
- [ ] Optimisation. (never gonna check this one off)
- [ ] Use what each platform can do. 32 bit bignum *dih*gits and double decimals off the CE, the pc / web / nspire are way faster than the eZ80 and run the same 16 bit digits and float rn
- [x] Expand combines like terms after every step instead of at the end. (x+1)^7 was 5 min at 100% and ^8 ran out of memory, 2^n raw terms before anything got collected

## calc 1

- [x] Derivatives, one rule a line (product, quotient, chain, trig), at a value too
- [x] Limits. plug in, cancel, l'Hopital, and to ∞ / -∞
- [x] Integrals. table, u-sub, by parts (LIATE), sin / cos powers, partial fractions over rational roots, roots of quadratics (complete the square, trig substitution), with steps
- [x] Tangent lines, critical points, max / min and inflections, implicit *dih*rivatives
- [x] Increasing / decreasing intervals, increasing(f,x)
- [x] One-sided limits, a 4th argument of 1 or -1, limit(abs(x)/x,x,0,1)
- [x] Limits that need the conjugate, sqrt(x^2+x) - x is 1/2
- [x] A limit that doesn't exist says DNE (the two sides *dih*fer, or sin / cos of something growing keeps going round, but x+sin(x) is still inf since the wave can't hold x back), sec / csc / cot limits and poles from one side (1/sin(x) from the right is ∞), a sin or cos times something going to 0 (x^2 cos(9/x) is 0)
- [x] d/dx of an integral with x in a limit (the fundamental theorem), and a definite integral from a to a is 0
- [x] Steps for limits at inf the paper way (*dih*vide by the top power, the conjugate, l'Hopital for inf/inf)
- [x] More integrals: sqrt(1-x^2) and sqrt(x^2+1) forms, 1/(x^2+bx+c) with irrational roots, e^x sin(x), x atan(x), x^5 e^x, abs(x), sec and csc, tan^n, sec^n, sin^2 cos^2, int(x), ceil(x) and sign(x) between numbers (cut at the jumps). And x/(x^4+1), atan(x)/x^2, x^2 asin(x), x/sqrt(x+1), sqrt(x)/(1+x), sin(3x)cos(2x), 1/(1+sin(x)), 1/(2+cos(x)) and the rest of the fractions in sin and cos (t = tan(x/2)), tan^3 sec, (sin(x)+cos(x))^2, x/(x^2+2x+5)^2, x^2/(x^2+1)^2, sin(2x)/(1+cos(x)), e^x sin(x) cos(x), x e^x sin(x), cos(ln(x)). x^2/sqrt(x+1) and up, acos(x)^2. Left: atan(x)/x (no elementary answer).
- [x] Integrals answer without the extra constants (ln(2abs(1+x^2))/2)
- [x] Improper integrals, integral(f,x,a,inf) with an infinite bound or a hole at an end or inside, as limits of the antiderivative. 1/x^2 from 1 to inf is 1, ln(x) from 0 to 1 is -1, and inf, -inf or DNE when it runs off (1/x from -1 to 1 is DNE, no principal value). gaussians k e^(-A x^2 + B x + C) over -inf to inf (or half of one from 0 / to 0) are sqrt(pi) shaped, e^(-x^2) is sqrt(pi). sin(a x)/x is pi/2 from 0 to inf (pi over the whole line) and sin(a x)^2/x^2 is a pi/2 (a pi), a > 0. tan / sec^2 / cot holes (pi/2 + pi N) are fine when no member is inside, so tan(x) from 0 to pi/2 is inf. no steps for them
- [x] Average value, area between curves, the mean value theorem (and Rolle's) and continuity at a point, average(, area(, mvt( and continuous(
- [x] Finding f from f' or f'' and its starting values, initial(
- [x] Absolute maximum and minimum on a closed interval, the ends plus where f' is 0 or isn't there, absolute(
- [x] Volume of a solid of revolution, discs, washers and shells about y=c or x=c, with the integral set up above the answer, an inf end works (1/x from 1 to inf turned about y=0 is pi, a shell that grows without bound is inf), volume(
- [x] Arc length and the surface area of a curve turned about the x axis, arclength( and surface(, with the integral set up above the answer. 1 + f'^2 is put over one bottom and checked for a perfect square so the root comes out (x^3/6 + 1/(2x) from 1 to 2 is 17/12). roots that stay under the integral (sqrt(x)) have no antiderivative here and come out numeric (arclength(sqrt(x),0,4) is 4.646788, a pole at one end is pulled in with x = a + (b-a)t^2)
- [x] Linear approximation, the tangent line at a, its value at the number being estimated and the real f there, linear(
- [x] Differentials, dy = f'(a) dx next to the real change in y, delta(
- [x] Infinite series, sum(f,k,from,inf): geometric, telescoping (partial fractions), 1/k^p (pi^2/6 and the other even ones), c b^k/k! (e^b, minus the first terms when it starts late), p(k) r^k with p up to degree 2 (n/2^n is 2), the n-th term and ratio tests, the alternating series test (ln(2), pi^2/12 and pi/4 for the three famous ones), comparison with 1/k and 1/k^2, else the number to 7 digits
- [x] Power series, radius(f,k,x,from): the ratio test, the radius and centre, and what each end does with the series tests above. [-2, 2) for x^k/(k 2^k), radius 0 and infinity too
- [x] Newton's method, x2 up to xn from a first guess as decimals, newton(
- [x] Riemann sums, riemann(
- [x] The limit definition of the *dih*rivative, f(x+h), f(x+h)-f(x) and the limit of that over h, definition(

## later

- [x] Long answers wrap at the + and - onto lines (layout_wrapped). a wide answer that isn't a sum (a long fraction) is read by stepping into it, the view follows the cursor. still open: scroll without browsing
- [x] Inequalities. solve with < > ≤ ≥, sign chart, with one ln or sqrt in it too (ln(x)<1 is 0 < x < e), trig ones over one period (sin(x)>1/2 is 2Npi + pi/6 < x < 2Npi + 5pi/6)
- [x] Slope, distance and midpoint commands
- [x] Parallel and perpendicular lines
- [ ] Transformations
- [x] Geometry formulas (area, perimeter, volume, angles). circle( box( polygon( etc, angles from triangle and polygon
- [x] Probability (nCr, nPr, and pand / por for independent events)
- [x] GCD, LCM and prime factorisation
- [x] True / false for a bare equation or inequality, 23x=22x is false and says x = 1
- [x] Percent. over 100 like the nspire, from the catalog (the 84 has no % key), ?!▸ on the nspire
- [ ] Defining and calling functions like f(x)
- [x] Domain and range. range(f,x) does pieces between holes and asymptotes, sine and cosine waves, tan and cot are all reals, periodic f with no holes (sin(x)cos(x), cos(x)^2-sin(x)) from the members of f' = 0, periodic f with poles (sec(x), tan(x)^2, 1/(1+sin(x))) per branch between holes, and a wave added to a term that runs off (x+sin(x)) is all reals
- [x] Factoring with more than one variable (x²−y²)
- [x] Nonlinear systems. two equations, two letters, by substitution. when that gives up and one equation solves exactly for a letter it goes into the other and the points come out numeric (system(e^x=y,y=x+2), not in degrees)
- [x] Cubics with no rational root
- [x] Complex roots in solve
- [x] Slant asymptotes
- [ ] Unit circle display
- [x] Triangle solver
- [x] Amplitude
- [x] Roots to a polynomial and back (roots, fromroots)
- [x] Inverse functions
- [x] Ellipses and hyperbolas, equation to points and back. lined up with the axes only
- [x] Piecewise functions. a command for now, no brace template
- [x] Ghost parens, the fraction grabbing the last term, ans when a line starts with an operator
- [x] Show-the-work steps. quadratics, radicals, exp / log / abs, rational equations, trig equations, inequalities, polynomials that factor, expand and factor, tangent / critical / extrema / inflect / implicit, *dih*rivatives, limits and integrals have them. linear systems, a line with a curve and cubics without a rational root (cardano) have them too. and simplify a phase at a time (cancel, multiply out, over one bottom). improper integrals (an infinite end, a hole at an end, -inf to inf), inverse, fromroots, the domain of a root or a log and the asymptotes of a fraction have pages too. a page too long for the screen starts with its working folded under the line it belongs to (a cursor line, right / enter opens it, left closes it), so far for the cardano *dih*scriminant, each quadratic factor of a polynomial and the *dih*rivative rule lines of the tangent / extrema family, sign charts with 3 or more gaps, the working of a u-substitution and the u, dv, du, v of a by parts. a click on a line flips its working. the calc commands have pages too: normal(, taylor(, increasing(, sum(, product(, radius(, average(, area(, volume(, arclength(, surface(, mvt(, continuous(, absolute(, initial( (f' to f, and f'' to f with f(a), f'(a), not with f(a), f(b)), riemann(, definition(, linear(, delta( and newton( (not an area or volume that comes in 4 or more pieces, taylor of sin or cos past order 6, e^x past 7 and ln(x) at 1 past 5 are over the 24 lines, and so is x^6 e^x by parts). a fraction equation shows the multiplying, *dih*stributing and cancelling, a system with fractions the row times its LCD, a limit its bounds and the limits of its parts, a sum its sigma, the test and the numbers. the rule over a line is what you'd write in the margin (a formula or symbol, (uv)' = u'v + uv', int x^n dx = x^(n+1)/(n+1), ( )^2, D < 0), not a sentence. a line wider than the screen slides with left / right, < and > show what's off the edge

## more-later

- [ ] Sets `{}`.
- [ ] Matrices `[]`.
- [ ] Expanding formula-based functions into formulas.
- [ ] Unit conversion.
- [ ] Wizards.
- [ ] Graphs.
