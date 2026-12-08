type it the way the textbook writes it, and the integrator stops giving up (ﾉ^ヮ^)ﾉ*:･ﾟ♪

## what's new

- **`given(`**: give it what the problem gives you, `given(integral(f,x,1,5)=9.2, integral(f,x,4,5)=3.8, integral(f,x,1,4))` is 5.4. limit laws and values and slopes work too
- **your own functions**: `f(x)=x^2+1`, then `f(3)`, `f(a+1)` and `integral(f(x),x,0,1)`
- **real templates** for integral, limit, Σ, Π, d/dx at a point and nCr, and every command takes the other ways to write it (`a <= x <= b`, `x = a`, `(x, y)` points, `sum(f, k=1, 4)`)
- **usage lines**: a command with nothing in its brackets says how it's used, errors read the same way everywhere, and the catalog is a page per section
- **more steps**, every in-between line: `divide(`, `apart(`, `inverse(`, `domain(`, `asym(`, improper integrals, `+ C`, `taylor(` to order 8
- **integrals that used to give up**: repeated factors, `1/(x^4+1)`, `1/(x^6+1)`, `1/(x^8+1)`, `cos(x)tan(3x)`, `sinh(x)^3cosh(x)^2`, `e^(ax)` times any power of sin or cos, asinh / acosh / atanh by parts
- **solve and limits**: exact trig roots through `t = tan(x/2)`, `3^(x+1)-3^x=18`, `2^x=3^(x-1)`, logs in any base, `(2^x+3^x)^(1/x)` at infinity
- **the desktop is a window**: menu bar, command palette (Ctrl + K), right click, a button panel, redo
- `toint(` and `tosum(`, `discriminant(`, `parabola(`, commands inside commands, and a smaller CE build (no `printf`, 9.9 KB of RAM back)

the whole list is here: https://cloveian.github.io/fluxion/docs/releases/

## install

**TI-84 Plus CE**: send `Fluxion-TI84CE-TIConnectCE.b84` with TI Connect CE (or `Fluxion-TI84CE-TiLP.tig` with TiLP, or unzip `Fluxion-TI84CE-loose-files.zip` and send the files one by one), run `FLUXINST` once, and Fluxion shows up under apps. on OS 5.5 or newer you need [arTIfiCE](https://yvantt.github.io/arTIfiCE/) first, and the [CE C libraries](https://github.com/CE-Programming/libraries/releases) (`clibs.8xg`) have to be on the calculator. Fluxion is about 1 MB on the calculator now, so check you have the archive room, and back the calculator up first

**TI-Nspire CX / CX II**: install [Ndless](https://ndless.me) (r2022 on a CX II with OS 6.4.0.74, or r2021 on a CX with OS 4.5.5), send `Fluxion-Nspire.tns` with the TI software or TiLP, and open it from My Documents. `home` quits it

**Linux (uber-beta)**: unpack `Fluxion-Linux-x86_64-0.3.0(uber-beta).tar.gz` anywhere and run `./fluxion.sh`. it's not officially supported yet, and it keeps everything in `fluxion-data/` next to it

want to see it first? it runs in your browser: https://cloveian.github.io/fluxion/
