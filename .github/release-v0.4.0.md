fewer "no solution"s, fewer integrals that stay integrals, and a few answers that were just wrong aren't anymore (╯°□°)╯

## what's new

- **letters in answers**: `solve(x^2+a x=0,x)` is `0` and `-a`, `integral(1/(x^2+a^2)^2,x)`, `limit((1+1/x)^(a x),x,inf)`, `factor(x^2+(a+b)x+ab)`. when a command can't do it with a letter in it, it says it needs numbers besides x and not "no solution"
- **complex numbers**: `1/(a+b i)`, `(1+i)/(1-i)`, `re(1/(a+i b))`, systems with an `i` in them, and `gcd(` and `lcm(` of polynomials
- **improper integrals**: `integral(e^(-x^2),x,-inf,inf)` is `sqrt(pi)`, `integral(sin(x)/x,x,0,inf)` is `pi/2`, `area(` and `volume(` take `inf` ends (Gabriel's horn), `arclength(sqrt(x),0,1)` is exact
- **series, limits, range, extrema**: `sum(n/2^n,n,1,inf)`, `limit(x^10/e^x,x,inf)`, `range(tan(x))`, `extrema(sin(x)+cos(x))`, and inequalities like `solve(sin(x)>1/2,x)`
- **answers that were just wrong**: `asin(sin(2))`, `100!/98!`, `0/0`, `solve(1/(x+1)=0)`, `integral(1/(x+i),x)`, `abs(3+4i)^2`, and about 60 crashes when memory ran out
- **longer names**: `var(rate)` makes `rate` one variable
- **about 4 times faster** on the engine, and `make NO="volume area"` builds without commands you don't want

the whole list is here: https://cloveian.github.io/fluxion/docs/releases/

## install

**TI-84 Plus CE**: send `Fluxion-TI84CE-TIConnectCE.b84` with TI Connect CE (or `Fluxion-TI84CE-TiLP.tig` with TiLP, or unzip `Fluxion-TI84CE-loose-files.zip` and send the files one by one), run `FLUXINST` once, and Fluxion shows up under apps. on OS 5.5 or newer you need [arTIfiCE](https://yvantt.github.io/arTIfiCE/) first, and the [CE C libraries](https://github.com/CE-Programming/libraries/releases) (`clibs.8xg`) have to be on the calculator. Fluxion is about 1.2 MB on the calculator now (the CE build is 1,195,344 bytes, v0.3.0 was 1,027,524), so check you have the archive room, and back the calculator up first

**TI-Nspire CX / CX II**: install [Ndless](https://ndless.me) (r2022 on a CX II with OS 6.4.0.74, or r2021 on a CX with OS 4.5.5), send `Fluxion-Nspire.tns` with the TI software or TiLP, and open it from My Documents. `home` quits it

**Linux (uber-beta)**: unpack `Fluxion-Linux-x86_64-0.4.0.uber-beta.tar.gz` anywhere and run `./fluxion.sh`. it's not officially supported yet, and it keeps everything in `fluxion-data/` next to it

want to see it first? it runs in your browser: https://cloveian.github.io/fluxion/
