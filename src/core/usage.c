#include "core/usage.h"
#include "engine/flx_features.h"

#include <string.h>

/* a command's page: its usage first, blue lines (!) for the other ways to write it, then what it does and an example */
static const struct { const char *word, *text; } pages[] = {
    IF_SUBST({ "subst", "subst(f, x=a)\n!also subst(f, a [,x])\nf with x put in as a, worked out\nsubst(x^2+1, x=3) -> 10" },)
    IF_INVERSE({ "inverse", "inverse(f [,x])\nx and y swapped, then solved for y\ninverse(2x+3) -> (x-3)/2" },)
    IF_DISCRIMINANT({ "discriminant", "discriminant(f [,x])\nb^2 - 4ac of a quadratic, the coefficients can be letters\ndiscriminant(12x^2-36x+c) -> -48c+1296\n!one solution when it is 0: solve(-48c+1296=0, c)" },)
    IF_PARABOLA({ "parabola", "parabola(r1, r2, vy)\n!also parabola((h,k), (x1,y1))\nfrom two roots and the vertex's y, or the vertex and a point on it\nparabola(1, 5, 8) -> y = -2x^2+12x-10" },)
    { "expand", "expand(f)\nmultiplies it out\nexpand((x+2)^3) -> x^3+6x^2+12x+8" },
    { "factor", "factor(f)\npolynomials over the rationals, whole numbers to primes\nfactor(x^2-5x+6) -> (x-3)(x-2)\nfactor(360) -> 2^3 3^2 5" },
    { "solve", "solve(eq [,x])\nequations and inequalities\nsolve(x^2-4=0) -> x = -2, 2\nsolve(x^2-4<0) -> -2 < x < 2\n!the steps: Tools, show steps" },
    { "system", "system(eq1, eq2 [,x, y])\nlinear up to 6 equations, nonlinear two\nsystem(x+y=3, x-y=1) -> x = 2, y = 1" },
    IF_SLOPE({ "slope", "slope((x1,y1),(x2,y2))\n!also slope(x1, y1, x2, y2)\nslope((1,2),(4,8)) -> 2" },)
    IF_DIST({ "dist", "dist((x1,y1),(x2,y2))\n!also dist(x1, y1, x2, y2)\ndist((0,0),(3,4)) -> 5" },)
    IF_MID({ "mid", "mid((x1,y1),(x2,y2))\n!also mid(x1, y1, x2, y2)\nmid((1,2),(4,8)) -> (5/2, 5)" },)
    IF_PAR({ "par", "par(m, (x1,y1))\n!also par(m, x1, y1)\nthe line with slope m through the point\npar(2,(1,3)) -> y = 2x+1" },)
    IF_PERP({ "perp", "perp(m, (x1,y1))\n!also perp(m, x1, y1)\nthe line across slope m through the point\nperp(2,(1,3)) -> y = (-x+7)/2" },)
    IF_FROMROOTS({ "fromroots", "fromroots(r1, r2, ... [,x])\nthe polynomial with those roots\nfromroots(1,2,3) -> x^3-6x^2+11x-6" },)
    IF_TANGENT({ "tangent", "tangent(f, x=a)\n!also tangent(f, a [,x])\nthe tangent line at x = a\ntangent(x^2, x=3) -> y = 6x-9" },)
    IF_NORMAL({ "normal", "normal(f, x=a)\n!also normal(f, a [,x])\nthe line across the tangent at x = a\nnormal(x^2, x=3) -> y = (-x+57)/6" },)
    IF_CRITICAL({ "critical", "critical(f [,x])\nwhere f' = 0 or isn't there, as far as solve gets\ncritical(x^3-3x) -> x = -1, 1" },)
    IF_EXTREMA({ "extrema", "extrema(f [,x])\nmax and min, f'' tells which\nextrema(x^3-3x) -> max (-1, 2), min (1, -2)" },)
    IF_INFLECT({ "inflect", "inflect(f [,x])\nwhere f'' = 0 or isn't there, and changes sign\ninflect(x^3-3x) -> inflection (0, 0)" },)
    IF_INCREASING({ "increasing", "increasing(f [,x])\nwhere f' > 0 and where f' < 0\nincreasing(x^3-3x) -> up x < -1 or x > 1" },)
    IF_TAYLOR({ "taylor", "taylor(f, x=a, n)\n!also taylor(f, a, n [,x])\npolynomial up to x^n, n up to 8\ntaylor(sin(x), x=0, 3) -> x - x^3/6" },)
    IF_IMPLICIT({ "implicit", "implicit(eq [,y [,x]])\ndy/dx of a curve in x and y\nimplicit(x^2+y^2=25) -> dy/dx = -x/y" },)
    IF_AVERAGE({ "average", "average(f, a<=x<=b)\n!also average(f, a, b [,x])\nthe integral over b - a\naverage(x^2, 0<=x<=3) -> 3" },)
    IF_AREA({ "area", "area(f, g [,a<=x<=b])\n!also area(f, g, a, b [,x])\nbetween two curves, from crossing to crossing\nwithout the limits\narea(x, x^2) -> 1/6" },)
    IF_MVT({ "mvt", "mvt(f, a<=x<=b)\n!also mvt(f, a, b [,x])\nthe c where f'(c) is the slope from a to b\nmvt(x^2, 0<=x<=4) -> c = 2" },)
    IF_VOLUME({ "volume", "volume(f, g, a<=x<=b, y=c|x=c)\n!also volume(f, g, a, b, y=c [,x])\nturned about the line y=c or x=c\ndiscs, washers or shells, set up shown\nvolume(x, 0, 0<=x<=1, y=0) -> pi/3" },)
    IF_ABSOLUTE({ "absolute", "absolute(f, a<=x<=b)\n!also absolute(f, a, b [,x])\nbiggest and smallest on [a,b]\nabsolute(x^3-3x, -2<=x<=3) -> max (3, 18)" },)
    IF_INITIAL({ "initial", "initial(g, f(a)=A [,f(b)=B])\n!also initial(g, (a,A) [,(b,B)])\n!or initial(f', 1, a, A [,x])\ng is f' with one point, f'' with two\ninitial(2x, f(1)=3) -> f = x^2+2" },)
    IF_RIEMANN({ "riemann", "riemann(f, a<=x<=b, n [,side])\n!also riemann(f, a, b, n, side [,x])\nthe sum of n rectangles, n up to 50\nside: left, middle (the default) or right\nthe numbers -1, 0 and 1 work too\nriemann(x^2, 0<=x<=1, 4, right) -> 15/32" },)
    IF_LINEAR({ "linear", "linear(f, x=a, x0)\n!also linear(f, a, x0 [,x])\nthe tangent line, its value at x0, f(x0)\nlinear(sqrt(x), x=4, 4.1) -> 81/40" },)
    IF_NEWTON({ "newton", "newton(f, x=x1, n)\n!also newton(f, x1, n [,x])\nx2 up to xn as decimals, n up to 10\nnewton(x^2-2, x=1, 4) -> 1.5, 1.4166667, 1.4142157" },)
    IF_DEFINITION({ "definition", "definition(f [,x=a])\n!also definition(f, a, x)\nf' as the limit of (f(x+h)-f(x))/h\ndefinition(x^2) -> 2x" },)
    IF_DELTA({ "delta", "delta(f, x=a, dx)\n!also delta(f, a, dx [,x])\ndy = f'(a) dx and the real change\ndelta(x^2, x=3, 0.1) -> dy = 3/5, 61/100" },)
    IF_ARCLENGTH({ "arclength", "arclength(f, a<=x<=b)\n!also arclength(f, a, b [,x])\nthe length of the curve, set up shown\narclength(x^2, 0<=x<=1) -> sqrt(5)/2 + ln(sqrt(5)+2)/4" },)
    IF_SURFACE({ "surface", "surface(f, a<=x<=b)\n!also surface(f, a, b [,x])\nthe area turned about the x axis, f >= 0" },)
    IF_TOINT({ "toint", "toint(f, a<=x<=b)\nthe limit of a Riemann sum as the integral\ntoint(x ln(2+x^2), 2<=x<=3)" },)
    IF_GIVEN({ "given", "given(fact, ..., target)\nanswers from facts about an unknown f: integral(f,x,a,b) = value, limit(f,x,a) = value, or f(a) = value and deriv(f,x,a) = slope\n!f, g and h are the functions when a ( follows, any letter for integrals and limits\ngiven(integral(f,x,1,5)=9.2, integral(f,x,4,5)=3.8, integral(f,x,1,4)) -> 5.4\ngiven(limit(f,x,2)=3, limit(g,x,2)=4, limit(f*g+x,x,2)) -> 14\ngiven(f(2)=3, deriv(f,x,2)=1, g(2)=4, deriv(g,x,2)=5, deriv(f*g,x,2)) -> 19" },)
    IF_TOSUM({ "tosum", "tosum(f, a<=x<=b)\nthe integral as the limit of right-end sums\ntosum(x^2, 0<=x<=1)" },)
    IF_CONTINUOUS({ "continuous", "continuous(f, x=a)\n!also continuous(f, a [,x])\nthe limits from each side against f(a)\ncontinuous(abs(x)/x, x=0) -> a jump" },)
    IF_SUM({ "sum", "sum(f, a<=k<=b)\n!also sum(f, k, a, b) and sum(f, k=a, b)\nb can be inf for a series\nsum(k^2, 1<=k<=4) -> 30\nsum(1/k^2, 1<=k<=inf) -> pi^2/6" },)
    IF_PRODUCT({ "product", "product(f, a<=k<=b)\n!also product(f, k, a, b)\nproduct(k, 1<=k<=5) -> 120" },)
    IF_RADIUS({ "radius", "radius(f, k, x [,from])\nthe radius and interval of convergence\nradius(x^k/k, k, x) -> radius 1, [-1, 1)" },)
    { "integral", "integral(f, a<=x<=b) or the template\nthe limits are optional, down and up reach them\nintegral(x^2, 0<=x<=3) -> 9" },
    { "limit", "limit(f, x=a) or the template\n!x=a+ from the right, x=a- from the left, a can be inf\nlimit(sin(x)/x, x=0) -> 1\nlimit(1/x, x=0+) -> inf" },
    IF_PIECEWISE({ "piecewise", "piecewise(f1, c1, f2, c2, ... [,x=v])\nconditions like x<0 or 1<x<=3\nx=v gives the value there" },)
    IF_ELLIPSE({ "ellipse", "ellipse(eq | (h,k),(vx,vy),(fx,fy))\ncenter, vertex and focus, or the equation\nellipse(x^2+4y^2=4) -> center, vertices, foci" },)
    IF_HYPERBOLA({ "hyperbola", "hyperbola(eq | (h,k),(vx,vy),(fx,fy))\ncenter, vertex and focus, or the equation" },)
    IF_TRIANGLE({ "triangle", "triangle(a,b,c,ab,bc,ca)\ngive 3 of the 6 (one a side), blank the rest\nab is the angle between sides a and b" },)
};

int usage_lines(const char *word, const char **out, int max) {
    static char buf[420];
    unsigned i;
    char *p;
    int n = 0;

    for(i = 0; word != NULL && i < sizeof pages / sizeof pages[0]; i++)
        if(strcmp(word, pages[i].word) == 0)
            break;
    if(i == sizeof pages / sizeof pages[0])
        return 0;
    strncpy(buf, pages[i].text, sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    for(p = buf; n < max; ) {
        out[n++] = p;
        p = strchr(p, '\n');
        if(p == NULL)
            break;
        *p++ = '\0';
    }
    return n;
}
