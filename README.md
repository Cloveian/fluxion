<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="media/logo-dark.svg">
    <img src="media/logo-light.svg" alt="Fluxion" height="56">
  </picture>
</h1>

**A CAS for the TI-84 Plus CE** (and the TI-Nspire CX / CX II) that I'm trying to make simplify better than the TI-Nspire CAS does. You type math the way it looks (stacked fractions, roots, exponents), press enter, and get an exact answer. It does calc 1 now too, and it can show its work.

<p>
  <img src="media/simplify.png" width="49%" alt="Simplifying a fraction, a root and factoring a cubic">
  <img src="media/solve.png" width="49%" alt="Solving a quadratic and a derivative">
</p>
<p>
  <img src="media/calculus.png" width="49%" alt="A tangent line, a taylor polynomial and the area between two curves">
  <img src="media/steps.png" width="49%" alt="The steps page of an integral by parts, the u, dv, du and v written out under the rule">
</p>

**[Try it in your browser](https://cloveian.github.io/fluxion/)** (compiled to WebAssembly), what changed lately is in the [release notes](docs/releases.md)

## What it does
(sorry for the massive block of text, I'm too lazy to make it look nice rn ( • ᴗ - ) ✧)

- enter simplifies, cancels stuff in fractions, pulls square factors out of roots ($\sqrt{35\cdot108} \to 6\sqrt{105}$), keeps everything as exact fractions. By hand, it comes out as one fraction: $\frac{6x}{x+1}-\frac{5}{x+1} \to \frac{6x-5}{x+1}$
- commands take the way you'd write it: `riemann(f, 2 <= x <= 14, 6, left)`, `tangent(f, x = 3)`, `slope((1,2),(4,8))`, `initial(2x, f(1) = 3)`. the catalog is a page per section (Algebra, Calculus, Functions, Templates, Keys, All: the soft keys or left and right switch), and shift (alpha on the CE) + right on a row opens a page with how to use it and an example
- other answer forms one key away: expanded, factored, decimal (`[2nd][enter]` cycles them, `[alpha][enter]` is a decimal just once)
- `factor(` and `expand(`, more than one letter too, $x^2-y^2 \to (x-y)(x+y)$
- `solve(` polynomials (cubics with no nice root too), with letters in it ($\frac{3x-y}{x+y}=\frac{5}{8} \to x = \frac{13y}{19}$), trig equations, complex roots, and inequalities with a sign chart ($x^2-4<0 \to -2<x<2$)
- systems, linear and 2x2 nonlinear ($x^2+y^2=25,\ y=x+1$)
- calculus: `d/dx(`, `integral(` (u-substitution, by parts, partial fractions, trig substitution, improper ones), `limit(` (one-sided, at infinity, l'Hôpital), and the calc 1 commands, `tangent(`, `taylor(`, `critical(`, `extrema(`, `area(`, `volume(`, `arclength(`, `newton(`, `riemann(`, `initial(`, series with `sum(` and `radius(`, and more (the full list is in [docs/features.md](docs/features.md))
- show the work: Tools -> show steps on an answer writes it out the way you would on paper, the rule in the margin and the numbers on the page, for equations, derivatives, limits, integrals and the calc commands. long pages fold their working under the line it belongs to, and the rules in blue are typeset as math (`divide(` and `apart(` have pages too)
- trig / log / hyperbolic identities, complex numbers
- functions: domain, range, holes and asymptotes (slant ones too), inverse, amplitude, piecewise, roots to a polynomial and back
- geometry: a triangle solver, shape formulas (`circle(`, `cone(`, `polygon(` ...), slope / distance / midpoint, parallel and perpendicular lines, ellipses and hyperbolas from the equation or from points
- gcd, lcm, prime factors, nCr / nPr, and probability of independent events
- an actual 2D editor with templates for fractions, roots, exponents, $\lvert x\rvert$, integrals, limits, sums, products and $\binom{n}{r}$, ghost close parens, select / cut / copy / paste, and the cursor moves through all of it
- Nspire-style layout: history on top (arrow up into it to reuse an answer), input on the bottom, the five keys under the screen open folders of commands
- on a PC (`make run`) it's a resizable window with a menu bar, a Ctrl + K command palette, right click, a panel of buttons for what a keyboard hasn't got, and the steps can sit right under an answer in the history
- variables you can store and look through, degrees / radians, a few colour themes, and the screen goes off by itself when you leave it

It's still a work in progress: no graphs yet, and some answers are slow on the calculator ┐(￣ヘ￣)┌ Everything it does right now is in [docs/features.md](docs/features.md), and the [docs](https://cloveian.github.io/fluxion/docs/) have how I designed it and what's planned.

## Install

### TI-84 Plus CE

1. If you're on OS 5.5 or newer, jailbreak with [arTIfiCE](https://yvantt.github.io/arTIfiCE/) and get a shell like [Cesium](https://github.com/mateoconlechuga/cesium)
2. Send the [CE C libraries](https://github.com/CE-Programming/libraries/releases) (`clibs.8xg`) to the calculator
3. From [releases](https://github.com/Cloveian/fluxion/releases), send `Fluxion-TI84CE-TIConnectCE.b84` with TI Connect CE, or `Fluxion-TI84CE-TiLP.tig` with TiLP (or unzip `Fluxion-TI84CE-loose-files.zip` and send `FLUXINST.8xp` and all the `FLUXAP` files, `FLUXAP.0` to `FLUXAP.12`)
4. Run `FLUXINST` once, and Fluxion shows up under apps. If an older Fluxion is already installed, delete it from the mem menu first

The app is a bit over 790 KB, so keep some archive space free and run a garbage collect before installing.

**Back up the whole calculator first** (TI Connect CE or TiLP, everything in memory, and the OS if you can). The installer writes straight into the calculator's flash, and an installer that goes wrong can leave the OS invalid so you have to reinstall it. An earlier build of this installer did exactly that on a real calculator, the cause is fixed and checked, but it's cheap to be safe.

### TI-Nspire CX / CX II

1. Install [Ndless](https://ndless.me): r2022 on a CX II with OS 6.4.0.74, or r2021 on a CX with OS 4.5.5 (a CX II on 6.3 has to update to 6.4 first)
2. Send `Fluxion-Nspire.tns` from [releases](https://github.com/Cloveian/fluxion/releases) (or build it yourself with `make nspire`, see Building, it ends up as `bin-nspire/Fluxion.tns`) over with the TI software or TiLP, and open it from My Documents
3. `home` quits it

### Linux (uber-beta, not officially supported)

The desktop version, `Fluxion-Linux-x86_64-0.2.0(uber-beta).tar.gz` from [releases](https://github.com/Cloveian/fluxion/releases). Unpack it anywhere and run `./fluxion.sh`. SDL3 is in the folder, everything it saves goes in `fluxion-data/` next to it, and the keys are in `README-linux.txt`. It's only been run on one machine (Arch, Hyprland) and needs a recent glibc, so expect it to be janky.

## Keys

| Key | Does |
|---|---|
| `[enter]` | simplify |
| `[2nd][enter]` | next answer form, `[alpha][enter]` a decimal just once |
| `[y=]` ... `[graph]` | the folders: Algebra, Calculus, Functions, Templates, Tools. A number picks, past 9 it's `[alpha]` + A, B, C like the Nspire, and `→` opens a folder inside a folder |
| `[alpha][x,t,θ,n]` | fraction (`[alpha][y=]` works too, like the TI) |
| `[2nd][math]` | `=` (for `solve(`), `[math]` is `<` `>` `≤` `≥` |
| `[2nd]`, `[alpha]`, `[on]` | work on the next key, or hold them down. Tap twice to lock, once more to unlock. `[2nd][alpha]` + a letter is a capital |
| `↑` | into the history, `[enter]` pastes that answer where the cursor is |
| `[alpha]` + `←` `→` | select, `[on]` + `[1]` `[2]` `[3]` is cut, copy, paste |
| `[on]`+`[mode]` | stop it if it's taking forever |
| Tools, show steps | on the highlighted answer (`↑` into the history first). `↑` `↓` move along the lines, `→` or `[enter]` opens a line's working, `←` closes it, a line wider than the screen slides with `←` `→` |
| `[clear]` | backspace, `[on]`+`[clear]` clears the line (the screen too if the line's empty) |

Variables are lowercase, like on the Nspire.

### On the Nspire

The keys do what they do in its own OS, so most of it you already know:

| Key | Does |
|---|---|
| `enter` | simplify, `ctrl` `enter` a decimal just once |
| `menu` | the folders drop down from the top, a number opens one, `esc` goes back. On the catalog or the steps page it lists that page's keys |
| `ctrl` `x²` `^` `e^x` `10^x` | √, ⁿ√, ln, log |
| `trig` `π▸` `?!▸` | all 12 trig functions, π e i ∞ θ °, and ! % ° |
| `ctrl` `÷`, `ctrl` `=` | fraction, and `=` `≠` `<` `>` `≤` `≥` |
| `shift` + arrows | select, `ctrl` `X` `C` `V` cut, copy, paste (plain text both ways, so it works with other programs and pages), `ctrl` `Z` or `ctrl` `esc` undo |
| `del`, `ctrl` `del` | backspace, clear the line |
| `esc` | close whatever's open, and stop it if it's taking forever |
| `ctrl` `+` `-` | brightness |

The catalog (`cat`) shows the key for anything that has one.

## Building

Needs the [CE C toolchain](https://github.com/CE-Programming/toolchain) (v15):

```sh
make                          # all of the ones below, one after the other
make ce                       # bin-app/Fluxion.8ek, the app
make installer                # bin-installer/, the app + its installer (see installer/README.md)
make bundle                   # bin-bundle/, the installer as one .b84 (TI Connect CE) and one .tig (TiLP)
make release                  # tests, both calculators, the bundles, and all the files to send in release/Fluxion-<version>/
make test                     # PC build + engine tests
make run                      # build and open the desktop window: what you type is what goes in, Esc just backs out (Ctrl+Q quits)
./build-pc/fluxion-desktop    # the same without the build
./build-pc/fluxion-app        # the window with the keyboard standing in for the calculator's keys
make web                      # web/build/, the same thing for a browser (needs emscripten)
make nspire                   # bin-nspire/Fluxion.tns, for Ndless on the TI-Nspire CX / CX II (needs the Ndless SDK, runs on a CX II, keys like its own OS)
```

The PC build needs SDL3. In `fluxion-app`, Shift is `[alpha]`, Alt is `[2nd]`, and Ctrl is `[on]` (when you tap them by themselves). `fluxion-desktop` has none of that: Enter, Backspace and the arrows do what they say, Shift + left and right select, Ctrl + C, X, V, Z and A work as usual, there is a menu bar along the top (File, Edit, View, the five folders and Help, Alt + F / E / V / H or F10 opens it, hover moves along it) and a status strip along the bottom. F1 to F5 are the folders (Algebra, Calculus, Functions, Templates, Tools, and show steps is the first one in Tools), on a page they are the page's buttons, F6 is the variables, F7 the mode page, F8 a panel of buttons (in a wide window, click them like keys), Tab and Shift + Tab go from box to box of a template (Ctrl + Tab is the symbols), Ctrl + K is the command palette (type a few letters of a command or a menu entry, Enter does it) and Ctrl + Shift + K the catalog. Ctrl + `+` / `-` / `0` zoom the window (it remembers), F11 is fullscreen and Ctrl + Q quits. `make web` and `make test` also build the demo page and the tests, `tools/check_demos.py` plays the page's demo keys through the app to see they still end on the right answer.

## LLM use

i did (and still do) the design and the core of it myself, the engine work, editor, layout, platform code n' stuff. agents did the 'busywork', and in the grand scheme of things it's small stuff: a function or a file each, sitting on top of all that, written from a spec i gave it, then merged by me.

- **simple (for a calculator) features**: the triangle solver, amplitude, probability of independent events, ellipses and hyperbolas, piecewise, roots / fromroots, discriminant, parabola and inverse, the shape formulas, 2x2 nonlinear systems, and the editor's ghost brackets, the fraction grabbing the last term and `ans` autofill
- **a few more of those**: complex roots in solve, slant asymptotes, cubics with no rational root, factoring with two letters, domain, gcd / lcm / nCr / nPr, and slope / dist / mid / par / perp
- **ui bits**: brightness and the light theme, the catalog's categories, the padlock icons
- **the grind**: timing every test line, and a couple of speedups that came out of that
- **bug hunting**: crash sweeps and bisecting, which turned up a surprising number of bugs in upstream PineappleCAS (no hate)
- small refactors
- **the test rows**: the expected answers for the steps pages and the app's commands (`test/app_steps.expected`, `test/app_answers.expected`) get written from the program's output by a helper, and i check that only the lines i meant to change moved
- **the verification runs**: sanitizer sweeps (ASan / UBSan, leaks too), the sympy fuzz over every mode, out of memory sweeps, `make budget`, and playing the page's demos through the app, reporting only what fails
- **docs catching up**: the features table, README rows and the call sites after a rename
- (some of) the website, CSS / layout and the demo problems (no 'content' besides those)
- **rebase**: some of the calc 1 work i did on my laptop i did not realizing it wasnt up to date and there were a bunch of conflicts i didnt want to deal with.

## Credits

- The math engine started as [PineappleCAS](https://github.com/nathanfarlow/PineappleCAS) by Nathan Farlow (MIT), what I changed is in [`src/engine/README.md`](src/engine/README.md)
- [imath](https://github.com/creachadair/imath) by Michael J. Fromberger (MIT) for big numbers
- Fonts from the X11 misc-fixed set (public domain)
- Built with the [CE C toolchain](https://github.com/CE-Programming/toolchain)
- The app installer is [CEaShell-Installer](https://github.com/RoccoLoxPrograms/CEaShell-Installer) by RoccoLox Programs, with a small sanity check patched in (`installer/patches/`)
- The text on the desktop and web versions is [DejaVu Sans](https://dejavu-fonts.github.io/) subsets (`src/render/vfonts-LICENSE.txt`), and the Linux build ships [SDL3](https://libsdl.org) (zlib)
- The keypad on the web page was measured off [CEmu](https://github.com/CE-Programming/CEmu)'s, and the Nspire one off a photo of the real calculator, with its key order and labels from [Firebird](https://github.com/nspire-emus/firebird)'s keypad (no code or images from either)

## License

MIT, see [LICENSE](LICENSE). The engine has its own MIT license in [`src/engine/LICENSE`](src/engine/LICENSE).
