# Releases

## v0.4.0 - 2026-12-16

Fewer "no solution"s, fewer integrals that stay integrals, and a few answers that were just wrong aren't anymore (╯°□°)╯

### New toys

- **Letters in answers.** `solve(x^2+a x=0,x)` is `0` and `-a`, `solve((x-a)(x-b)=0,x)` is `a` and `b`, `solve(x^4+a x^2+b=0,x)` works, and so do `integral(x^2/(x+a),x)`, `integral(1/(1+a^2 x^2),x)`, `integral(1/(x^2+a^2)^2,x)`, `limit((1+1/x)^(a x),x,inf)` (`e^a`), `sum(a (-1)^k/k,k,1,inf)` and `factor(x^2+(a+b)x+ab)`. When a command can't do it with a letter in it, it says it needs numbers besides x and not "no solution".
- **Complex numbers.** `1/(a+b i)` is `(a-b i)/(a^2+b^2)` (letters are real), `(1+i)/(1-i)` is `i`, `re(1/(a+i b))` is `a/(a^2+b^2)`, systems with an `i` in them solve, and `gcd(` and `lcm(` take polynomials, `gcd(x^2-1,x^2-2x+1)` is `x-1`.
- **Improper integrals.** `integral(e^(-x^2),x,-inf,inf)` is `sqrt(pi)` (shifted and scaled ones too), `integral(sin(x)/x,x,0,inf)` is `pi/2`, odd integrals over the whole line that converge are 0, and `area(` and `volume(` take `inf` ends, so the volume of `1/x` from 1 to infinity turned about y=0 is `pi` (Gabriel's horn). `abs(` inside an integral cuts at every root of what's inside it, `integral(abs(sin(x)),x,0,2pi)` is 4.
- **Arc length.** `arclength(sqrt(x),0,1)` is exact, and when there is no antiderivative an end with a pole gets a number anyway, `arclength(sqrt(x),0,4)` is 4.646788.
- **Series and limits.** `sum(n/2^n,n,1,inf)` is 2, `sum(x^k/k!,k,0,inf)` is `e^x`, `sum((-1)^k/k,k,1,inf)` is `-ln(2)`, `radius((2k)! x^k/(k!)^2)` is 1/4, `limit(x^10/e^x,x,inf)` is 0 at any degree and `limit(n!/n^n,n,inf)` is 0.
- **Range and extrema.** `range(tan(x))` is every real, `range(sin(x))` is -1 to 1, `range(e^x+e^(-x))` is `y >= 2`, and `extrema(sin(x)+cos(x))` is a max `sqrt(2)` at `pi/4 + 2Npi` and a min at `5pi/4 + 2Npi`.
- **Inequalities and roots.** `solve(ln(x)<1)` is `0 < x < e`, `solve(sin(x)>1/2,x)` is `2Npi + pi/6 < x < 2Npi + 5pi/6`, and when the ends won't come out exact they come out as numbers. `solve(sin(x)cos(x)=1/2,x)` is `n pi + pi/4`, `x^(2/3)=4` is -8 and 8, and `cos(pi/8)` and `sin(pi/12)` have exact values.
- **Names longer than one letter.** `var(rate)` makes `rate` one variable, so `rate*time` isn't r times a times t times e. Declared names are kept with the rest of what you've saved.
- **Build a smaller CE app.** The CE app keeps getting bigger, so you can leave out what you don't use. `make NO="volume area"` builds without those commands (58 of them can go), and `NO=steps` leaves out the steps pages. When it was added, taking out all 58 commands saved 217 KB (the app went from 1,031,850 to 814,444 bytes), `NO=steps` alone saved 155 KB, and `given(` by itself is 43 KB of that.

### Glow up

- **Faster.** The engine does the same work in about a quarter of the time on the PC (the test file's engine time went from 4.4 s to under 1 s). The slow part was trying the same pairs of terms over and over, and it now remembers the ones that came to nothing. Limits at infinity give up on a function past 150 nodes and `K!/(K+12)!` is 5 times faster.
- **Every command in its own file, and why that matters.** `applied`, `calc1`, `polyfn`, `series`, `tri`, `geom`, and the integral, solve, limit and factor engines are folders now. A command used to be a branch in one big `if` ladder plus an entry in the catalog, and that is what kept all of them in the build whether anything used them or not. Now each file brings its own table row, so a command nobody asks for isn't linked in at all. The split on its own doesn't save a byte, and it doesn't change anything you type. What it gives you is `NO=`, a smaller app on a calculator that's running out of room, and a new command that is one file and one row. `integrate.c` was 4,772 lines, a quarter of the whole engine, and isn't one file anymore.
- **Checked.** The sympy fuzz and the Rubi integral bench (0 wrong), the crash sweep that fails the nth allocation (now up to 12000 and over the steps pages), and the sanitizers.

### Unbroke

- `acos(x)sqrt(3-x^2)` had an antiderivative that wasn't one, it stays an integral. `asin(sin(2))` was 2 and is `pi-2`. `100!/98!` is 9900 and `9!/12!` is `1/1320`.
- `abs(x)+x=0` said every value, `solve(1/(x+1)=0)` said `x = 1/0`, `0/0` was 1, `deriv(sqrt(x),x,0)` was `1/(0*2)` and `solve(x/0=1,x)` said `x = 0`. A fraction with a zero bottom is "undefined, divides by 0" now.
- `integral(1/(x+i),x)` lost its imaginary part, `system((2+i)x+3y=1,x-i y=2)` said FALSE, and `abs(3+4i)^2` was `24i-7`.
- `inflect((x^2+1)/x)` had a point at 0 with `y = 1/0`. `integral(x/(1+x^10),x,-inf,inf)` and `integral(1/(1+X^5),X,-inf,inf)` ran for over a minute, and a root of a root never finished.
- About 60 places crashed when memory ran out, in `area(`, `volume(`, the steps pages and the integral rules. They check now.

### Before you install on a CE

- **Back up the whole calculator first.** The installer writes straight into flash; it should be safe, but there have been hickups in the past.
- **Fluxion is bigger.** The CE build is 1,195,344 bytes (v0.3.0 was 1,027,524), so check you have the archive room before sending it.

### Not yet

- `integral(1/((2x+3i+2)(3x+2i+1)),x)` runs for minutes. It finds the complex roots and then spends its time on the many terms of the answer.
- `limit(ln(x),x,0)` stays a limit, a two sided limit at the edge of a domain doesn't answer with the one side that exists.
- No graphs and no matrices, and a longer name has to be declared with `var(` first.

## v0.3.0 - 2026-12-07

Type it the way the textbook writes it, and the integrator stops giving up (ﾉ^ヮ^)ﾉ*:･ﾟ♪

### New toys

- **`given(`.** Give it what the problem gives you and it finds the rest. `given(integral(f,x,1,5)=9.2, integral(f,x,4,5)=3.8, integral(f,x,1,4))` is 5.4. Swapped limits and a renamed variable work, so do the limit laws (`limit(f*g,x,2)`), and so do values and slopes (`f(2)=3`, `deriv(f,x,1)=1`) through the chain and product rules. Up to 8 facts, under Applications.
- **Your own functions.** `f(x)=x^2+1` defines one, and `f(3)`, `f(a+1)` and `integral(f(x),x,0,1)` use it. It's stored with the names. A letter you never defined is a function too: `deriv(f(x)*g(x),x,2)` is `f'(2)g(2)+g'(2)f(2)`.
- **More ways to write a command.** `a <= x <= b` and `x = a` in `riemann(`, `area(`, `average(`, `volume(`, `arclength(`, `tangent(`, `taylor(`, `newton(` and the rest, `integral(f, a<=x<=b)`, `limit(f, x = a)` (and `x = 0+` for a side), `sum(f, k=1, 4)`, points as `(x, y)` in `slope(`, `dist(`, `mid(`, `par(`, `perp(` and the conics, `initial(g, f(a)=A)`, and `riemann(` takes left, middle or right as words.
- **Real templates.** Integral, limit, Σ, Π, d/dx at a point and nCr, in the Templates menu. Paste goes into them, a comma goes on to the next slot, and a typed `integral(`, `limit(`, `sum(` or `product(` folds into the template when it runs. On the desktop Tab and Shift+Tab go box to box and the box you're in is outlined.
- **`toint(` and `tosum(`.** `tosum(x^2, 0<=x<=1)` writes the limit of sums, `toint(` takes one back to the integral. Answers with an integral, limit or sum go back into the history as the real templates.
- **`discriminant(` and `parabola(`.** `discriminant(f [,x])` gives b^2 - 4ac, letters allowed. `parabola(r1, r2, vy)` and `parabola((h,k), (x1,y1))` give the quadratic from its roots and a vertex height, or from a vertex and a point on it.
- **A command inside a command** runs innermost first, and asking the same thing twice gives the answer back from the history without doing the work again.
- **It says how it's used.** A command with nothing in its brackets prints its usage (`riemann()` is `riemann(f, a<=x<=b, n [,l|M|r])`). Usage lines are as short as a calculator's, one form each, `[,x]` for the optional ones, and every error reads the same way: `no memory`, `no steps`, `no solution`, `what: reason`. Right on a catalog row opens its usage page, the forms and an example.
- **The catalog is a page per section** (Algebra, Calculus, Functions, Templates, Keys and All, which lists everything). Soft keys or left and right switch pages.
- **Textbook input.** `sin^4(x)` works and `sin^-1(x)` is asin. Typed text works like writing it, so `x^2` ends at the next operator and a `-` after an operator is a negate. Pasted plain text works (`x^2+1`, `x²`, `×`, `π`, nested commands) and copy gives plain text.
- **More steps, and every line of them.** The in-between lines are all on the page now, with the formula rules, `+ C` on indefinite integrals and the `=` signs lined up. New pages for `divide(`, `apart(`, `inverse(`, `domain(` of a root or a log, `asym(`, `fromroots(`, `subst(`, `radius(` when the ratio goes to 0 or infinity, `initial(` from f(a) and f(b), d/dx of an integral with x as a bound, and improper integrals (an infinite end, a hole at an end, or both ends). `taylor(` pages go to order 8. On the desktop the steps can sit under their answer in the history.
- **The desktop is a window now.** A menu bar (File, Edit, View, the five folders, Help, Alt + the underlined letter), a status strip, a command palette on Ctrl + K that takes the command and what goes in it, right click on the input line or a history entry, redo on Ctrl + Y, and a button panel under the input line (F8) with the keys that aren't on a keyboard, open from the start and remembering its tab. Typed `π`, `×` and `≤` go in as the keys that make them, `/` makes a fraction, and the window comes back at the size you closed it at. `make run` opens it.

### Glow up

- **Integrals that used to come back as an integral.** Repeated factors of any degree (`1/(x^2+1)^3`, `1/(x^5(4+6x)^2)`), `1/(x^4+1)`, `1/(x^4+3)`, `1/(x^5+1)`, `1/(x^6+1)`, `1/(x^8+1)`, `1/(x^3-2)`, a fraction in the bottom (`1/(13+2/x+15x)`), trig of different multiples of x (`cos(x)tan(3x)`, `sqrt(1+cos(x))`), hyperbolic ones (`sinh(x)^3cosh(x)^2`, `1/cosh(x)^3`, `x sinh(x)cos(x)`), `e^(ax)` times any power of sin or cos, `2^x sin(x)^2`, `3^x cos(2x)`, `x^8 e^x`, `(x^2+x-5)e^x/(x-1)^2`, asinh, acosh, atanh and acot by parts, `ln(x+sqrt(x^2-1))`, and `|q|` between a and b cuts at the roots of q.
- **Tidier answers.** `cos(2asin(x))`, `sin(4asin(x))` and `3(x-2/3)^2+4/9` don't show up in answers any more, and `ln|sqrt(x)|` is `ln|x|/2`.
- **Solve.** Exact roots for trig through `t = tan(x/2)` (`sin(x)+cos(x)=1`, `sin(3x)=sin(x)`, `sec(x)=2`), `3^(x+1)-3^x=18`, `2^x=3^(x-1)`, `x^(2/3)-x^(1/3)=2`, `log(x)+log(x-3)=1` in any base, `ln(x)^2-ln(x)-2=0`, and `sinh(x)=1`, `cosh` and `tanh` too. A root that's a whole fraction of pi comes out as that fraction.
- **Limits.** `(2^x+3^x)^(1/x)` at infinity is 3, `(sin(x)/x)^(1/x^2)` at 0 is `e^(-1/6)`, hyperbolics head off like their e powers, and floor, ceil and sign at a jump are DNE when the two sides differ.
- **The page.** The demos play `given(`, your own functions, `discriminant(`, `parabola(`, the templates and the catalog pages, and the Nspire ones play on the PC too (`make build-pc/fluxion-app-nspire`, `check_demos.py nspire`).
- **Smaller on the CE.** The calculator build drops `printf` (8.5 KB) and the steps pages share their working space (9.9 KB of RAM back).
- **Checked.** The class-problem bench and the Rubi integral bench (1847 right, 0 wrong, the rest it says it can't do) and the sympy fuzz cover all of it.

### Unbroke

- The CE said `no memory` on almost everything after the layers work. The heap is 16 KB (history boxes drawn from the rows, undo 4 deep, 6 history entries, a 3 KB save buffer).
- The catalog crashed the Nspire on its first open. A `char` is unsigned there, so a -1 became 255 and indexed past an array. It was found on the PC with the Nspire's key table, not on the calculator.
- `limit(floor(x),x,2)` was 2, `e^x = 2^x` had roots at -200, and `sqrt(x)+x^(1/4)=2` squared itself for three minutes.
- `sin(x)=sqrt(3)cos(x)` printed `2atan(-3/3^(1/2))`, `integral(sec(x)cos(x))` hung, and `x sec(x)` took 20 seconds to say no.
- `volume(` with a pile of cubic roots took minutes. Over 15 roots it gives a decimal tagged (numeric) in about a second.
- `inf` inside a word like infinite drew the ∞ sign.
- Out of memory crashes in `definition(`, `4!-4`, `tosum(`, `apart(` and `slope(`, and two null pointers in the integral rules. Every integral that wasn't a fraction leaked 24 KB over the test file.
- Picking `discriminant(` from the catalog said unsupported, its name is 12 letters and the buffer held 11.

### Before you install on a CE

- **Back up the whole calculator first.** The installer writes straight into flash, and an earlier build of it left a real calculator with an invalid OS. That bug is fixed and the installer refuses to write when it sees it, but a backup costs nothing.
- **Fluxion is about 1 MB** on the calculator now (the CE build is 1,027,524 bytes), so check you have the archive room before sending it.

### Not yet

- No graphs, no matrices, and variables are still one letter (`xiy` is x times i times y).
- The curly ƒ is the desktop's, the calculators draw a plain f.
- A few things are slow or skipped on the calculator: `x^2/(x^5+1)` and `x^m/(x^12+1)`, and `limit(2 3^x/5^x, x, inf)` isn't solved.

## v0.2.0 - 2026-11-29

Calc 1 is in, answers can show their work, and Fluxion has a desktop version (ﾉ◕ヮ◕)ﾉ*:･ﾟ✧

### New toys

- **Show the work, nearly everywhere.** Tools -> show steps on the highlighted answer works for `solve(`, systems, inequalities, `expand(`, `factor(`, `simplify`, derivatives, limits, integrals and all the calc commands below. Each rule over a line is what you'd write in the margin (`(uv)' = u'v + uv'`, `int x^n dx = x^(n+1)/(n+1)`), not a sentence, and the numbers go on the page. Long pages fold their working under the line it belongs to (a `+` marks it, right or enter opens it), and a line wider than the screen slides with left and right.
- **Calc 1 commands.** `tangent(`, `normal(`, `critical(`, `extrema(`, `inflect(`, `implicit(`, `increasing(`, `taylor(`, `average(`, `area(` (across crossings too), `volume(` (discs, washers and shells), `arclength(`, `surface(`, `mvt(`, `continuous(`, `absolute(`, `initial(` (from f' or f''), `riemann(`, `linear(`, `delta(`, `newton(` and `definition(`.
- **Series.** `sum(` and `product(` (geometric, telescoping, 1/k^p, the ratio, alternating and integral tests, else the number to 7 digits) and `radius(` for power series, with what each end does.
- **More integrals.** Trig substitution, completing the square, by parts with u, dv, du and v written out, partial fractions, `e^x sin(x)`, `x atan(x)`, `x^5 e^x`, and improper ones (`1/x^2` from 1 to inf is 1).
- **More limits.** DNE when it doesn't exist, the conjugate, l'Hopital, at inf and the squeeze, each with its steps.
- **A desktop version.** `fluxion-desktop` (a Linux uber-beta tarball below, or build it from source with SDL3): a resizable HiDPI window, real vector text, Ctrl + and - zoom (remembered), F11 fullscreen, typed input with the usual Ctrl shortcuts, mouse, and your own theme on top of the presets.

### Glow up

- The integral sign grows with what's in it, and brackets and roots are drawn as smooth strokes on the desktop and web builds.
- The fuzz against sympy covers limits, integrals and the calc commands now.

### Unbroke

- `0^(-1/2)` was 0, it's 1/0.
- `initial(` put an i in the constant at a point where f' isn't real, and `mvt(1/x,-1,1)` opened a page that ended on x = +-i.
- Several wrong integrals (a jump in the antiderivative across a definite integral, a pole from a sin or cos on the bottom, `1/(sin^2+cos^2)` coming out 1/0) and out of memory crashes in the common denominator code.

### Linux (uber-beta)

- `Fluxion-Linux-x86_64-0.2.0(uber-beta).tar.gz` is the desktop version for Linux. It's **not officially supported yet**: it's only been run on one machine (Arch, Hyprland), it can be janky, and the calculators are still what Fluxion is for.
- Unpack it anywhere and run `./fluxion.sh`. SDL3 is in the folder, it keeps everything (history, settings, zoom) in `fluxion-data/` next to it, and it needs a recent glibc (built on 2.44).
- The keys and what's missing are in `README-linux.txt` inside.

### Before you install on a CE

- **Back up the whole calculator first.** The installer writes straight into flash, and an earlier build of it left a real calculator with an invalid OS. That was an appvar naming bug (the 11th appvar was looked up as the 2nd), it's fixed and the installer now refuses to write when it sees it, but a backup costs nothing.

### Not yet

- No graphs, no `f(x)` definitions, no matrices.
- A few commands are slow on the calculator (volumes with cubic roots).
- Commands take one strict form for now (`riemann(f, a, b, n, side)`, no `a <= x <= b`).

## v0.1.0 - 2026-11-22

Calculus shows up, the Nspire shows up, and a pile of wrong answers stops being wrong ٩(>ᴗ<)و

### New toys

- **Integrals.** `integral(f,x)` and `integral(f,x,a,b)`: constants, sums, constant multiples, a table of the usual ones, and u-substitution (`cos(3x)` is `sin(3x)/3` in one go). A definite one checks the domain first, so `1/x^2` from -1 to 1 stays an integral instead of coming out -2.
- **Limits.** `limit(f,x,a)` at a number, at ∞ and -∞, and from one side. Cancels, then l'Hôpital when nothing cancels. `sin(x)/x` is 1, `(1+1/x)^x` is e, as it should be.
- **Show the work.** Tools -> show steps works on the highlighted answer, for `solve(`, `d/dx(`, limits and integrals. Quadratics have a method menu on the soft keys (square root, factoring, completing the square, the formula, or optimal, which picks one). Derivatives show the rule on every line (product rule, power rule, ...).
- **Absolute value equations.** `abs(4x+4)=3` has two answers and solve knows both.
- **Percent.** `25%` is 1/4 and `20%*50` is 10. It's in the catalog, since the 84 has no % key.
- **Themes.** Dark, light, contrast, green, rose and paper, in the mode menu.
- **A clock for slow answers.** Past 5 seconds the top bar counts up and says `[on]+[mode]` stops it, so a slow one doesn't look like a frozen calculator.
- **TI-Nspire CX / CX II.** Fluxion runs on the Nspire through Ndless, and its keys do what the Nspire's own OS does (ctrl + x² is √, esc backs out a level, `[menu]` drops the folders down).
- **Folders in folders.** Algebra is the everyday nine, then Function info / Lines / Shapes / Solids / Conics / Probability. Past 9, rows are `[alpha]` + A, B, C.
- `cot⁻¹`, `sec⁻¹` and `csc⁻¹` are real functions, and the catalog works out its own key hints.
- The [web page](https://cloveian.github.io/fluxion/) has a card with a demo for each of these, and a switch between the TI-84 Plus CE and the TI-Nspire CX II, each playing its own keys.

### Glow up

- **Solve** throws out fake roots from squaring (`sqrt(x)=x-2`), and checks every root against what you typed, not what simplify turned it into.
- **Factoring** gets more: even quartics (`x^4+4`, `x^8-1`), grouping (`x^2+xy-x-y` is `(x-1)(x+y)`), and common factors in sums with more than one letter.
- **Cancelling** works with more letters (`(a^2-b^2)/(a-b)` is `a+b`) and through nested fractions.
- **Roots** are smaller: `4^(1/4)` is `sqrt(2)`, two term bottoms get rationalized (`7/(6-2sqrt(2))`), and `-2/sqrt(2)` shows as `-sqrt(2)`.
- **Complex:** `x^n = c` gives all n roots, and `ln` and `sqrt` of complex numbers have the right angle now.
- **Faster and steadier.** Sums of several letters print in a fixed order (`x^2+2xy+y^2+2x+2y+1`) and no longer hang the sort. `expand((x+y+z+1)^4)` takes about 30 times less work, and `^5` finishes.

### Unbroke

- `sqrt(x)=-1`, `e^x=-1` and `asin(x)=4` each answered with an x. They have none, no matter how nicely you ask.
- `abs(-3x)` came out `3x`, which is wrong for negative x.
- Systems handed back made up pairs (`sqrt(-7)` as a real answer). Nothing in a 600 system test set *dih*sagrees with sympy about how many real pairs there are now.
- Segfaults and crashes: running out of memory inside limits and steps, a stack overflow in `3x^4+4=0`, and a crash in systems with big numbers.
- `cbrt(` never parsed, `5*2^x` printed as `52^x`, and `factor((x^2-1)^2)` printed `((x-1)(x+1))^2`.
- Wrong answers that a sympy fuzz found in solve and limits (limits landing on `asin(2)` or `ln(-2)`, solutions that didn't check out).

## v0.0.1 - 2026-10-17

The first release: the app (`Fluxion-app.b84`) and the program (`Fluxion-program.b84`) for the TI-84 Plus CE. Everyone's got to start somewhere.

- Exact simplify with stacked fractions, roots and cancelling, with the answer in what you would write 'by hand', expanded, factored or decimal form.
- `factor(` and `expand(`, also with more than one letter.
- `solve(` for polynomials, cubics, equations with letters, trig, complex roots and inequalities. Systems, linear and 2x2 nonlinear.
- `d/dx(`, identities, complex numbers.
- Domain, range, holes and asymptotes, inverse, amplitude, piecewise, and roots to a polynomial and back.
- Geometry (triangle solver, shape formulas, lines, ellipses, hyperbolas), gcd / lcm / prime factors, nCr / nPr and probability.
- A 2D editor with templates, ghost brackets and selection, history, stored variables, degrees and radians, and a light theme.

