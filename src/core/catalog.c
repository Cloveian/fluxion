#include "core/catalog.h"
#include "engine/flx_features.h"

#include <stddef.h>

/*
    engine syntax reminders: capital single-letter variables, _ is subtract,
    - is negate, $ marks a slot the editor fills in.

    word is what you type to get the item: a run of letters in the editor gets split
    into the longest words from the left (see names.c), so typing s i n gets you sin.
*/

#define ITEM(name, label, word, kind, engine, have, note, help) \
    static const item_t name = { label, word, kind, engine, have, note, help, NULL };

/* stuff you type straight from the keypad */

/* numbers */
ITEM(it_digits,   "0-9",   NULL, ITEM_CHAR, "0-9",   HAVE_YES, NULL,
     "the digits. answers stay exact, 1/3 stays 1/3")
ITEM(it_point,    ".",     NULL, ITEM_CHAR, ".",     HAVE_YES, NULL,
     "decimal point. 2.5")
ITEM(it_negate,   "(-)",   NULL, ITEM_CHAR, "-",     HAVE_YES, "negate, not subtract",
     "negative sign, not the same as subtract")
ITEM(it_sci,      "E",     NULL, ITEM_CHAR, "[E]",   HAVE_YES, "scientific: 2E3",
     "times ten to a power. 2E3 -> 2000")

/* operators */
ITEM(it_plus,     "+",     NULL, ITEM_CHAR, "+",     HAVE_YES, NULL,
     "adds. 2+3 -> 5")
ITEM(it_minus,    "-",     NULL, ITEM_CHAR, "_",     HAVE_YES, NULL,
     "subtracts. 5-3 -> 2. negative numbers use (-)")
ITEM(it_times,    "x",     NULL, ITEM_CHAR, "*",     HAVE_YES, "shown as nothing, or a dot between numbers",
     "multiplies. 2*x shows as 2x")
ITEM(it_divide,   "/",     NULL, ITEM_CHAR, "/",     HAVE_YES, "typed inline, shown stacked (Nspire)",
     "divides, drawn as a stacked fraction. 6/4 -> 3/2")
ITEM(it_open,     "(",     NULL, ITEM_CHAR, "(",     HAVE_YES, NULL,
     "opens a group. 2(x+1)")
ITEM(it_close,    ")",     NULL, ITEM_CHAR, ")",     HAVE_YES, NULL,
     "closes a group or a function's input")
ITEM(it_comma,    ",",     NULL, ITEM_CHAR, ",",     HAVE_YES, "between arguments: logb(x,2)",
     "separates inputs. solve(2x=6,x)")
ITEM(it_equals,   "=",     NULL, ITEM_CHAR, "=", HAVE_PARTLY, "app splits the line, the engine has no equations",
     "equals sign, for solve, system, piecewise and the rest")

/* variables and constants */
ITEM(it_x,        "x",     NULL, ITEM_CHAR, "X", HAVE_YES, "shown lowercase",
     "the variable x")
ITEM(it_letters,  "a-z",   NULL, ITEM_CHAR, "A-Z", HAVE_YES, "shown lowercase, one letter each",
     "variables, one letter each")
ITEM(it_pi,       "pi",    "pi", ITEM_CHAR, "pi",   HAVE_YES, NULL,
     "3.14159..., kept exact. sin(pi/2) -> 1")
ITEM(it_e,        "e",     "e", ITEM_CHAR, "e",    HAVE_YES, "the constant, drawn bold",
     "2.71828..., drawn bold. ln(e) -> 1")
ITEM(it_i,        "i",     "i", ITEM_CHAR, "i",    HAVE_YES, "the constant, drawn bold",
     "imaginary unit, i^2 = -1. drawn bold")
ITEM(it_theta,    "theta", "theta", ITEM_CHAR, "theta", HAVE_YES, NULL,
     "the variable theta, for angles")
ITEM(it_inf,      "inf",   "inf", ITEM_CHAR, "inf", HAVE_YES, "typed inf, drawn as the sign",
     "infinity, for limits and series: limit(1/x, x=inf)")

/* powers and roots */
ITEM(it_power,    "x^n",   NULL, ITEM_TEMPLATE, "($)^($)",   HAVE_YES, "cursor jumps into the exponent",
     "power, cursor goes to the exponent. 2^5 -> 32")
ITEM(it_square,   "x^2",   NULL, ITEM_CHAR,     "^2",        HAVE_YES, NULL,
     "squares. 3^2 -> 9")
ITEM(it_recip,    "x^-1",  NULL, ITEM_CHAR,     "^(-1)",     HAVE_YES, NULL,
     "one over it. 4^-1 -> 1/4")
ITEM(it_sqrt,     "sqrt",  "sqrt", ITEM_TEMPLATE, "sqrt($)",  HAVE_YES, NULL,
     "square root. sqrt(8) -> 2sqrt(2)")
ITEM(it_cbrt,     "cbrt",  "cbrt", ITEM_TEMPLATE, "($)root($)", HAVE_YES, "3root: ROOT with index 3",
     "cube root. cbrt(27) -> 3")
ITEM(it_nroot,    "n-root", NULL, ITEM_TEMPLATE, "($)root($)", HAVE_YES, "index first",
     "root with any index, index first")

/* functions with their own key */
ITEM(it_sin,      "sin",   "sin", ITEM_FUNCTION, "sin($)",  HAVE_YES, NULL,
     "sine, radians. sin(pi/6) -> 1/2")
ITEM(it_cos,      "cos",   "cos", ITEM_FUNCTION, "cos($)",  HAVE_YES, NULL,
     "cosine, radians. cos(pi/3) -> 1/2")
ITEM(it_tan,      "tan",   "tan", ITEM_FUNCTION, "tan($)",  HAVE_YES, NULL,
     "tangent, radians. tan(pi/4) -> 1")
ITEM(it_asin,     "sin^-1", "asin", ITEM_FUNCTION, "asin($)", HAVE_YES, NULL,
     "inverse sine, radians. sin^-1(1/2) -> pi/6")
ITEM(it_acos,     "cos^-1", "acos", ITEM_FUNCTION, "acos($)", HAVE_YES, NULL,
     "inverse cosine, radians. cos^-1(0) -> pi/2")
ITEM(it_atan,     "tan^-1", "atan", ITEM_FUNCTION, "atan($)", HAVE_YES, NULL,
     "inverse tangent, radians. tan^-1(1) -> pi/4")
ITEM(it_cot,      "cot",   "cot", ITEM_FUNCTION, "cot($)",  HAVE_YES, NULL,
     "cotangent, 1/tan. cot(pi/4) -> 1")
ITEM(it_sec,      "sec",   "sec", ITEM_FUNCTION, "sec($)",  HAVE_YES, NULL,
     "secant, 1/cos. sec(0) -> 1")
ITEM(it_csc,      "csc",   "csc", ITEM_FUNCTION, "csc($)",  HAVE_YES, NULL,
     "cosecant, 1/sin. csc(pi/2) -> 1")
ITEM(it_acot,     "cot^-1", "acot", ITEM_FUNCTION, "acot($)", HAVE_YES, NULL,
     "inverse cotangent, 0 to pi. cot^-1(1) -> pi/4")
ITEM(it_asec,     "sec^-1", "asec", ITEM_FUNCTION, "asec($)", HAVE_YES, NULL,
     "inverse secant, cos^-1(1/x). sec^-1(2) -> pi/3")
ITEM(it_acsc,     "csc^-1", "acsc", ITEM_FUNCTION, "acsc($)", HAVE_YES, NULL,
     "inverse cosecant, sin^-1(1/x). csc^-1(2) -> pi/6")
ITEM(it_ln,       "ln",    "ln", ITEM_FUNCTION, "ln($)",   HAVE_YES, NULL,
     "natural log, base e. ln(e^2) -> 2")
ITEM(it_exp,      "e^x",   NULL, ITEM_TEMPLATE, "e^($)",   HAVE_YES, NULL,
     "e to a power, undoes ln. e^0 -> 1")
ITEM(it_log,      "log",   "log", ITEM_FUNCTION, "log($)",  HAVE_YES, "base 10",
     "log base 10. log(1000) -> 3")
ITEM(it_pow10,    "10^x",  NULL, ITEM_TEMPLATE, "10^($)",  HAVE_YES, NULL,
     "10 to a power, undoes log. 10^3 -> 1000")

/* folder-only (no direct key) */

/* Functions */
ITEM(it_sinh,     "sinh",  "sinh", ITEM_FUNCTION, "sinh($)",  HAVE_YES, NULL,
     "hyperbolic sine, (e^x-e^-x)/2. sinh(0) -> 0")
ITEM(it_cosh,     "cosh",  "cosh", ITEM_FUNCTION, "cosh($)",  HAVE_YES, NULL,
     "hyperbolic cosine, (e^x+e^-x)/2. cosh(0) -> 1")
ITEM(it_tanh,     "tanh",  "tanh", ITEM_FUNCTION, "tanh($)",  HAVE_YES, NULL,
     "hyperbolic tangent, sinh/cosh. tanh(0) -> 0")
ITEM(it_asinh,    "sinh^-1", "asinh", ITEM_FUNCTION, "asinh($)", HAVE_YES, NULL,
     "inverse hyperbolic sine. sinh^-1(0) -> 0")
ITEM(it_acosh,    "cosh^-1", "acosh", ITEM_FUNCTION, "acosh($)", HAVE_YES, NULL,
     "inverse hyperbolic cosine. cosh^-1(1) -> 0")
ITEM(it_atanh,    "tanh^-1", "atanh", ITEM_FUNCTION, "atanh($)", HAVE_YES, NULL,
     "inverse hyperbolic tangent. tanh^-1(0) -> 0")
ITEM(it_logb,     "log_b", "logb", ITEM_TEMPLATE, "logb($,$)", HAVE_YES, "argument first, then base",
     "log with any base. log_2(8) -> 3")
ITEM(it_abs,      "|x|",   "abs", ITEM_TEMPLATE, "abs($)",   HAVE_YES, NULL,
     "absolute value. |-5| -> 5")
ITEM(it_percent,  "%",     NULL, ITEM_CHAR,     "%",        HAVE_YES, NULL,
     "percent, over 100. 20%*50 -> 10")
ITEM(it_fact,     "!",     NULL, ITEM_CHAR,     "!",        HAVE_YES, NULL,
     "factorial. 5! -> 120")
ITEM(it_int,      "int",   "int", ITEM_FUNCTION, "int($)",   HAVE_YES, "floor, like the TI's int(",
     "rounds down, like the TI's int(. int(7/2) -> 3")
ITEM(it_gcd,      "gcd",   "gcd", ITEM_FUNCTION, "gcd($,$)", HAVE_YES, "numbers or polynomials, others stay as typed",
     "greatest common divisor. gcd(12,18) -> 6, gcd(x^2-1,x^2-2x+1) -> x-1")
ITEM(it_lcm,      "lcm",   "lcm", ITEM_FUNCTION, "lcm($,$)", HAVE_YES, "numbers or polynomials, others stay as typed",
     "least common multiple. lcm(4,6) -> 12")
ITEM(it_ncr,      "nCr",   "ncr", ITEM_FUNCTION, "nCr($,$)", HAVE_YES, "n first, then r, typed ncr(",
     "combinations, order doesn't matter. nCr(5,2) -> 10")
ITEM(it_npr,      "nPr",   "npr", ITEM_FUNCTION, "nPr($,$)", HAVE_YES, "n first, then r, typed npr(",
     "permutations, order matters. nPr(5,2) -> 20")
ITEM(it_floor,    "floor", "floor", ITEM_FUNCTION, "floor($)", HAVE_YES, "same as int(, it shows as int(",
     "rounds down. floor(-7/2) -> -4")
ITEM(it_ceil,     "ceil",  "ceil", ITEM_FUNCTION, "ceil($)", HAVE_YES, NULL,
     "rounds up. ceil(7/2) -> 4")
ITEM(it_round,    "round", "round", ITEM_FUNCTION, "round($)", HAVE_YES, "halves go away from 0 like the TI's",
     "nearest whole number. round(7/2) -> 4")
ITEM(it_sign,     "sign",  "sign", ITEM_FUNCTION, "sign($)", HAVE_YES, "numbers only, sign(x) stays",
     "-1, 0 or 1. sign(-4) -> -1")
ITEM(it_mod,      "mod",   "mod", ITEM_FUNCTION, "mod($,$)", HAVE_YES, "answer has the sign of the second one",
     "remainder, a - b floor(a/b). mod(-7,3) -> 2")
ITEM(it_min,      "min",   "min", ITEM_FUNCTION, "min($,$)", HAVE_YES, "numbers only, min(x,2) stays",
     "the smaller of two. min(2,3) -> 2")
ITEM(it_max,      "max",   "max", ITEM_FUNCTION, "max($,$)", HAVE_YES, "numbers only, max(x,2) stays",
     "the bigger of two. max(2,3) -> 3")
ITEM(it_binomial, "binomial", "binomial", ITEM_FUNCTION, "binomial($,$)", HAVE_YES, "same as nCr, it shows as nCr(",
     "same as nCr. binomial(5,2) -> 10")
ITEM(it_conj,     "conj",  "conj", ITEM_FUNCTION, "conj($)", HAVE_YES, "letters count as real",
     "complex conjugate. conj(3+4i) -> 3-4i")
ITEM(it_re,       "re",    "re", ITEM_FUNCTION, "re($)", HAVE_YES, "letters count as real",
     "real part. re(3+4i) -> 3")
ITEM(it_im,       "im",    "im", ITEM_FUNCTION, "im($)", HAVE_YES, "letters count as real",
     "imaginary part, without the i. im(3+4i) -> 4")
ITEM(it_arg,      "arg",   "arg", ITEM_FUNCTION, "arg($)", HAVE_YES, "radians, -pi to pi",
     "angle of a complex number. arg(1+i) -> pi/4")
IF_APART(ITEM(it_apart,    "apart",  "apart", ITEM_COMMAND, "apart($)", HAVE_PARTLY,
     "whole part, then a fraction per factor",
     "apart(f [,x]). partial fractions, rational roots and x^2 + c factors")
)
IF_DIVIDE(ITEM(it_polydiv,  "divide", "divide", ITEM_COMMAND, "divide($)", HAVE_YES,
     "quotient and remainder, numbers for coefficients",
     "divide(p, q [,x]). long division, numbers for coefficients")
)
IF_SUM(ITEM(it_sum,      "sum",    "sum", ITEM_COMMAND, "sum($)", HAVE_PARTLY,
     "added up (100 max), formula up to k^3, inf series",
     "sum(f, a<=k<=b). 100 terms at most, inf for a series")
)
IF_PRODUCT(ITEM(it_product,  "product", "product", ITEM_COMMAND, "product($)", HAVE_PARTLY,
     "multiplied out for numbers, product(k,k,1,n) is n!",
     "product(f, a<=k<=b). multiplies f, k from a to b")
)
IF_RADIUS(ITEM(it_radius,   "radius", "radius", ITEM_COMMAND, "radius($)", HAVE_PARTLY,
     "ratio test: radius, centre, what each end does",
     "radius(f, k, x [,from]). where a power series adds up")
)
IF_AMPLITUDE(ITEM(it_amplitude, "amplitude", "amplitude", ITEM_COMMAND, "amplitude($)", HAVE_PARTLY,
     "|A| of A sin(Bx+C)+D, or sqrt(a^2+b^2)",
     "amplitude(f [,x]). height of a sine or cosine wave")
)

IF_TANGENT(ITEM(it_tangent, "tangent", "tangent", ITEM_COMMAND, "tangent($)", HAVE_YES,
     "y = f'(a)(x-a)+f(a)",
     "tangent(f, x=a). tangent line at a. tangent(x^2,x=3) -> y = 6x-9")
)
IF_NORMAL(ITEM(it_normal, "normal", "normal", ITEM_COMMAND, "normal($)", HAVE_YES,
     "slope -1/f'(a), or x = a where f' is 0",
     "normal(f, x=a). line across the tangent at a")
)
IF_CRITICAL(ITEM(it_critical, "critical", "critical", ITEM_COMMAND, "critical($)", HAVE_PARTLY,
     "where f' = 0 or isn't there, real ones, as far as solve gets",
     "critical(f [,x]). where the slope is 0")
)
IF_EXTREMA(ITEM(it_extrema, "extrema", "extrema", ITEM_COMMAND, "extrema($)", HAVE_PARTLY,
     "f' = 0 or isn't there, and changes sign, max or min",
     "extrema(f [,x]). turning points, max and min")
)
IF_INFLECT(ITEM(it_inflect, "inflect", "inflect", ITEM_COMMAND, "inflect($)", HAVE_PARTLY,
     "f'' = 0 or isn't there, and changes sign",
     "inflect(f [,x]). where the bending changes sign")
)
IF_INCREASING(ITEM(it_increasing, "increasing", "increasing", ITEM_COMMAND, "increasing($)", HAVE_PARTLY,
     "where f' > 0 and f' < 0, as intervals",
     "increasing(f [,x]). where f goes up and where down")
)

IF_TAYLOR(ITEM(it_taylor,   "taylor", "taylor", ITEM_COMMAND, "taylor($)", HAVE_YES,
     "f(a)+f'(a)(x-a)+... up to the nth power, n up to 8",
     "taylor(f, x=a, n). polynomial up to x^n, n up to 8")
)
IF_IMPLICIT(ITEM(it_implicit, "implicit", "implicit", ITEM_COMMAND, "implicit($)", HAVE_PARTLY,
     "-(dF/dx)/(dF/dy) of left - right, y and x default",
     "implicit(eq [,y [,x]]). dy/dx of a curve")
)
IF_AVERAGE(ITEM(it_average, "average", "average", ITEM_COMMAND, "average($)", HAVE_PARTLY,
     "integral of f from a to b over b - a",
     "average(f, a<=x<=b). average value of f")
)
IF_AREA(ITEM(it_area, "area", "area", ITEM_COMMAND, "area($)", HAVE_PARTLY,
     "between curves, or where they cross without a, b",
     "area(f, g [,a<=x<=b]). between two curves")
)
IF_MVT(ITEM(it_mvt, "mvt", "mvt", ITEM_COMMAND, "mvt($)", HAVE_PARTLY,
     "c with f'(c) = slope from a to b, level f is Rolle",
     "mvt(f, a<=x<=b). the c where f'(c) is the mean slope")
)
IF_VOLUME(ITEM(it_volume, "volume", "volume", ITEM_COMMAND, "volume($)", HAVE_PARTLY,
     "discs and washers, shells for the same letter",
     "volume(f, g, a<=x<=b, y=c|x=c). solid of revolution")
)
IF_ABSOLUTE(ITEM(it_absolute, "absolute", "absolute", ITEM_COMMAND, "absolute($)", HAVE_PARTLY,
     "ends, f' = 0 and f' undefined, f defined on [a,b]",
     "absolute(f, a<=x<=b). biggest and smallest f gets")
)
IF_INITIAL(ITEM(it_initial, "initial", "initial", ITEM_COMMAND, "initial($)", HAVE_PARTLY,
     "f from f' or f'' and values at one or two points",
     "initial(g, f(a)=A [,f(b)=B]). f from g = f' or f''")
)
IF_RIEMANN(ITEM(it_riemann, "riemann", "riemann", ITEM_COMMAND, "riemann($)", HAVE_PARTLY,
     "left (-1), middle (0), right (1), n up to 50",
     "riemann(f, a<=x<=b, n [,side]). area estimate, n up to 50")
)
IF_LINEAR(ITEM(it_linear, "linear", "linear", ITEM_COMMAND, "linear($)", HAVE_PARTLY,
     "tangent at a, its value at x0 and f(x0)",
     "linear(f, x=a, x0). linear approximation at x0")
)
IF_NEWTON(ITEM(it_newton, "newton", "newton", ITEM_COMMAND, "newton($)", HAVE_PARTLY,
     "x2 to xn as decimals, about 7 digits, n up to 10",
     "newton(f, x=x1, n). Newton's method, n up to 10")
)
IF_DEFINITION(ITEM(it_definition, "definition", "definition", ITEM_COMMAND, "definition($)", HAVE_PARTLY,
     "f' as the limit of (f(x+h)-f(x))/h, or f'(a)",
     "definition(f [,x=a]). derivative from the limit")
)
IF_DELTA(ITEM(it_differential, "delta", "delta", ITEM_COMMAND, "delta($)", HAVE_PARTLY,
     "dy = f'(a) dx and the real change f(a+dx) - f(a)",
     "delta(f, x=a, dx). differential dy and real change")
)
IF_ARCLENGTH(ITEM(it_arclength, "arclength", "arclength", ITEM_COMMAND, "arclength($)", HAVE_PARTLY,
     "integral of sqrt(1+f'^2), set up above the answer",
     "arclength(f, a<=x<=b). length of the curve")
)
IF_SURFACE(ITEM(it_surface, "surface", "surface", ITEM_COMMAND, "surface($)", HAVE_PARTLY,
     "2 pi f sqrt(1+f'^2) integrated, f >= 0",
     "surface(f, a<=x<=b). area turned about x axis, f >= 0")
)
IF_TOINT(ITEM(it_toint, "toint", "toint", ITEM_COMMAND, "toint($)", HAVE_YES,
     "limit of a Riemann sum as an integral, worked",
     "toint(f, a<=x<=b). lim of the sum as an integral")
)
IF_GIVEN(ITEM(it_given, "given", "given", ITEM_COMMAND, "given($)", HAVE_YES,
     "answers from known integrals, limits, values and slopes of an unknown f",
     "given(integral(f,x,1,5)=9.2, integral(f,x,4,5)=3.8, integral(f,x,1,4)) -> 27/5")
)
IF_TOSUM(ITEM(it_tosum, "tosum", "tosum", ITEM_COMMAND, "tosum($)", HAVE_YES,
     "the integral as the limit of right-end sums",
     "tosum(f, a<=x<=b). the integral as lim of a sum")
)
IF_CONTINUOUS(ITEM(it_continuous, "continuous", "continuous", ITEM_COMMAND, "continuous($)", HAVE_PARTLY,
     "side limits vs f(a): removable, jump, infinite",
     "continuous(f, x=a). what kind of break at a, if any")
)

/* Templates */
ITEM(it_frac,     "n/d",   NULL, ITEM_TEMPLATE, "($)/($)", HAVE_YES, "empty fraction, cursor in the top",
     "empty fraction, type top then move down")
ITEM(it_parens,   "( )",   NULL, ITEM_TEMPLATE, "($)",       HAVE_YES, NULL,
     "parentheses with the cursor inside")
IF_PIECEWISE(ITEM(it_piecewise, "piecewise", "piecewise", ITEM_COMMAND, "piecewise($)", HAVE_PARTLY,
     "app only, conditions < > <= >= != chains",
     "piecewise(f1, c1, f2, c2, ... [,x=v]). conditions like x<0, 1<x<=3")
)

/* Algebra (commands) */
ITEM(it_simplify, "simplify", NULL, ITEM_COMMAND, NULL, HAVE_YES,
     "runs on enter: SIMP_ALL + canonical form",
     "runs on enter, simplifies the line")
ITEM(it_expand,   "expand", "expand", ITEM_COMMAND, "expand($)", HAVE_YES, "expand() with EXP_ALL",
     "expand(f). multiplies out. expand((x+1)^2) -> x^2+2x+1")
IF_SUBST(ITEM(it_subst,    "substitute", "subst", ITEM_COMMAND, "subst($)", HAVE_YES,
     "f with a number put in for x, worked out",
     "subst(f, x=a). f at x = a. subst(x^2+1, x=3) -> 10")
)
ITEM(it_evaluate, "evaluate", "eval", ITEM_COMMAND, "eval($)", HAVE_PARTLY,
     "exact only (big powers, factorials), no decimals",
     "eval(f). exact value, no decimals yet. eval(2^10) -> 1024")
ITEM(it_factor,   "factor", "factor", ITEM_COMMAND, "factor($)", HAVE_PARTLY,
     "over the rationals, more letters ok, no surds",
     "factor(f). over the rationals. factor(x^2-1) -> (x-1)(x+1)")
ITEM(it_solve,    "solve",  "solve", ITEM_COMMAND, "solve($)", HAVE_PARTLY,
     "linear, polynomials, cubics, trig, sign chart",
     "solve(eq [,x]). equations and inequalities. solve(x^2-4<0) -> -2 < x < 2")
ITEM(it_asym,     "asymptotes", "asym", ITEM_COMMAND, "asym($)", HAVE_PARTLY,
     "holes, vertical, horizontal, slant, rational only",
     "asym(f [,x]). holes and asymptotes of a fraction")
ITEM(it_domain,   "domain", "domain", ITEM_COMMAND, "domain($)", HAVE_PARTLY,
     "bottoms, even roots, logs of ax+b or one of x^2-1, tan",
     "domain(f [,x]). where f is defined, one root or log of anything, or several of ax+b")
IF_RANGE(ITEM(it_range,    "range",  "range", ITEM_COMMAND, "range($)", HAVE_PARTLY,
     "domain and asym cut pieces, turning points, ends",
     "range(f [,x]). the y values f takes, no trig yet")
)
ITEM(it_system,   "system", "system", ITEM_COMMAND, "system($)", HAVE_PARTLY,
     "linear: elimination. two nonlinear: substitution",
     "system(eq1, eq2 [,x, y]). linear, or two nonlinear")
IF_SLOPE(ITEM(it_slope,    "slope",  "slope", ITEM_COMMAND, "slope($)", HAVE_YES,
     "(y2-y1)/(x2-x1), message when vertical",
     "slope((x1,y1),(x2,y2)). slope(1,2,3,4) -> 1")
)
IF_DIST(ITEM(it_dist,     "distance", "dist", ITEM_COMMAND, "dist($)", HAVE_YES,
     "sqrt((x2-x1)^2+(y2-y1)^2), exact",
     "dist((x1,y1),(x2,y2)). dist(0,0,3,4) -> 5")
)
IF_MID(ITEM(it_mid,      "midpoint", "mid", ITEM_COMMAND, "mid($)", HAVE_YES,
     "both averages, shown as a point",
     "mid((x1,y1),(x2,y2)). point halfway between")
)
IF_PAR(ITEM(it_par,      "parallel", "par", ITEM_COMMAND, "par($)", HAVE_YES,
     "y = mx + b through the point",
     "par(m, (x1,y1)). line with slope m through a point")
)
IF_PERP(ITEM(it_perp,     "perpendicular", "perp", ITEM_COMMAND, "perp($)", HAVE_YES,
     "slope -1/m through the point, x = x1 when m is 0",
     "perp(m, (x1,y1)). line at right angles to slope m")
)
ITEM(it_roots,    "roots",  "roots", ITEM_COMMAND, "roots($)", HAVE_PARTLY,
     "solve(p=0,x) with complex roots on",
     "roots(eq [,x]). like solve, complex roots too")
IF_FROMROOTS(ITEM(it_fromroots,  "from roots", "fromroots", ITEM_COMMAND, "fromroots($)", HAVE_YES,
     "(x-r1)(x-r2)... expanded, letter at end is x",
     "fromroots(r1, r2, ... [,x]). polynomial with those roots")
)
IF_INVERSE(ITEM(it_inverse,  "inverse", "inverse", ITEM_COMMAND, "inverse($)", HAVE_PARTLY,
     "solves y = f(x) for x over the reals",
     "inverse(f [,x]). inverse(2x+3) -> (x-3)/2")
)
IF_DISCRIMINANT(ITEM(it_discr,    "discriminant", "discriminant", ITEM_COMMAND, "discriminant($)", HAVE_YES,
     "b^2-4ac of a quadratic, letters allowed in the coefficients",
     "discriminant(f [,x]). discriminant(12x^2-36x+c) -> -48c+1296")
)
IF_PARABOLA(ITEM(it_parabola, "parabola", "parabola", ITEM_COMMAND, "parabola($)", HAVE_YES,
     "y = ax^2+bx+c from two roots and the vertex y, or the vertex and a point",
     "parabola(r1, r2, vy). parabola(1, 5, 8) -> y = -2x^2+12x-10")
)
IF_TRIANGLE(ITEM(it_triangle, "triangle", "triangle", ITEM_COMMAND, "triangle($)", HAVE_YES,
     "sss sas asa aas ssa, floats in the app, angle mode",
     "triangle(a,b,c,ab,bc,ca). give 3, leave the rest empty")
)
IF_CIRCLE(ITEM(it_circle,   "circle", "circle", ITEM_COMMAND, "circle($)", HAVE_YES,
     "area, circumference, diameter",
     "circle(r). area, circumference, diameter")
)
IF_RECT(ITEM(it_rect,     "rectangle", "rect", ITEM_COMMAND, "rect($)", HAVE_YES,
     "area, perimeter, diagonal",
     "rect(l, w). area, perimeter, diagonal")
)
IF_SQUARE(ITEM(it_squareshape, "square", "square", ITEM_COMMAND, "square($)", HAVE_YES,
     "area, perimeter, diagonal",
     "square(s). area, perimeter, diagonal")
)
IF_TRAP(ITEM(it_trap,     "trapezoid", "trap", ITEM_COMMAND, "trap($)", HAVE_YES,
     "area, a and b the parallel sides",
     "trap(a, b, h). area, a and b the parallel sides")
)
IF_SPHERE(ITEM(it_sphere,   "sphere", "sphere", ITEM_COMMAND, "sphere($)", HAVE_YES,
     "volume, surface area",
     "sphere(r). volume, surface area")
)
IF_CYL(ITEM(it_cyl,      "cylinder", "cyl", ITEM_COMMAND, "cyl($)", HAVE_YES,
     "volume, surface area, side area",
     "cyl(r, h). volume, surface area, side area")
)
IF_CONE(ITEM(it_cone,     "cone", "cone", ITEM_COMMAND, "cone($)", HAVE_YES,
     "volume, slant, surface area",
     "cone(r, h). volume, slant, surface area")
)
IF_CUBE(ITEM(it_cube,     "cube", "cube", ITEM_COMMAND, "cube($)", HAVE_YES,
     "volume, surface area, diagonal",
     "cube(s). volume, surface area, diagonal")
)
IF_BOX(ITEM(it_box,      "box", "box", ITEM_COMMAND, "box($)", HAVE_YES,
     "volume, surface area, diagonal",
     "box(l, w, h). volume, surface area, diagonal")
)
IF_POLYGON(ITEM(it_polygon,  "polygon", "polygon", ITEM_COMMAND, "polygon($)", HAVE_YES,
     "angle sum, regular angles, diagonals, angle mode",
     "polygon(n). angle sum, angles of a regular one, diagonals")
)
IF_PAND(ITEM(it_pand,     "P(A and B)", "pand", ITEM_COMMAND, "pand($)", HAVE_YES,
     "pa*pb, exact, assumes independent events",
     "pand(pa, pb). both happen, independent. pand(1/2,1/3) -> 1/6")
)
IF_POR(ITEM(it_por,      "P(A or B)", "por", ITEM_COMMAND, "por($)", HAVE_YES,
     "pa+pb-pa*pb, exact, assumes independent events",
     "por(pa, pb). one or both, independent. por(1/2,1/3) -> 2/3")
)
IF_ELLIPSE(ITEM(it_ellipse,  "ellipse", "ellipse", ITEM_COMMAND, "ellipse($)", HAVE_PARTLY,
     "eq: the parts. points: the equation. no xy",
     "ellipse(eq | (h,k),(vx,vy),(fx,fy)). no tilted ones (xy)")
)
IF_HYPERBOLA(ITEM(it_hyperbola, "hyperbola", "hyperbola", ITEM_COMMAND, "hyperbola($)", HAVE_PARTLY,
     "eq: the parts. points: the equation. no xy",
     "hyperbola(eq | (h,k),(vx,vy),(fx,fy)). no tilted (xy)")
)

/* Calculus */
ITEM(it_deriv,    "d/dx",   "deriv", ITEM_TEMPLATE, "deriv($,X,X)", HAVE_YES, "derivative with respect to x",
     "deriv(f, x). derivative. d/dx(x^3) -> 3x^2")
ITEM(it_deriv_at, "d/dx at", NULL, ITEM_TEMPLATE, "deriv($,X,$)", HAVE_YES, "derivative evaluated at a value",
     "deriv(f, x, a). derivative at x = a. deriv(x^2,x,3) -> 6")
ITEM(it_integral, "integral", "integral", ITEM_TEMPLATE, "integral($,X)", HAVE_YES, "table + linearity + u-substitution",
     "integral(f, x [,a,b]). integral(x^2,x,0,3) -> 9")
ITEM(it_limit,    "limit",  "limit", ITEM_TEMPLATE, "limit($,X,$)", HAVE_YES, "straight in, on 0/0 cancel then l'Hopital",
     "limit(f, x, a). limit(sin(x)/x,x,0) -> 1")

/* Tools */
ITEM(it_id_basic, "basic identities", NULL, ITEM_SETTING, NULL, HAVE_YES, "SIMP_ID_GENERAL", NULL)
ITEM(it_id_trig,  "trig identities",  NULL, ITEM_SETTING, NULL, HAVE_YES, "SIMP_ID_TRIG", NULL)
ITEM(it_id_hyp,   "hyperbolic identities", NULL, ITEM_SETTING, NULL, HAVE_YES, "SIMP_ID_HYPERBOLIC", NULL)
ITEM(it_id_cplx,  "complex identities", NULL, ITEM_SETTING, NULL, HAVE_YES, "SIMP_ID_COMPLEX", NULL)
ITEM(it_id_tconst, "trig constants",  NULL, ITEM_SETTING, NULL, HAVE_YES, "SIMP_ID_TRIG_CONSTANTS", NULL)
ITEM(it_id_iconst, "inverse trig constants", NULL, ITEM_SETTING, NULL, HAVE_YES, "SIMP_ID_TRIG_INV_CONSTANTS", NULL)
ITEM(it_clear,    "clear history", NULL, ITEM_SETTING, NULL, HAVE_YES, NULL, NULL)
ITEM(it_steps,    "show steps", NULL, ITEM_SETTING, NULL, HAVE_YES, NULL, NULL)

/* the lists */

const item_t *const catalog[] = {
    &it_digits, &it_point, &it_negate, &it_sci,
    &it_plus, &it_minus, &it_times, &it_divide, &it_open, &it_close, &it_comma, &it_equals,
    &it_x, &it_letters, &it_pi, &it_e, &it_i, &it_theta, &it_inf,
    &it_power, &it_square, &it_recip, &it_sqrt, &it_cbrt, &it_nroot,
    &it_sin, &it_cos, &it_tan, &it_asin, &it_acos, &it_atan, &it_cot, &it_sec, &it_csc, &it_acot, &it_asec, &it_acsc, &it_ln, &it_exp, &it_log, &it_pow10,
    &it_sinh, &it_cosh, &it_tanh, &it_asinh, &it_acosh, &it_atanh, &it_logb, &it_abs, &it_percent, &it_fact, &it_int,
    &it_gcd, &it_lcm, &it_ncr, &it_npr, IF_AMPLITUDE(&it_amplitude,)
    IF_APART(&it_apart,) IF_DIVIDE(&it_polydiv,) IF_SUM(&it_sum,) IF_PRODUCT(&it_product,) IF_RADIUS(&it_radius,) &it_floor, &it_ceil, &it_round, &it_sign, &it_mod, &it_min, &it_max, &it_binomial, &it_conj, &it_re, &it_im, &it_arg,
    &it_frac, &it_parens, IF_PIECEWISE(&it_piecewise,)
    &it_simplify, &it_expand, IF_SUBST(&it_subst,) &it_evaluate, &it_factor, &it_solve, &it_asym, &it_domain, IF_RANGE(&it_range,) &it_system,
    IF_SLOPE(&it_slope,) IF_DIST(&it_dist,) IF_MID(&it_mid,) IF_PAR(&it_par,) IF_PERP(&it_perp,) &it_roots, IF_FROMROOTS(&it_fromroots,) IF_INVERSE(&it_inverse,) IF_DISCRIMINANT(&it_discr,) IF_PARABOLA(&it_parabola,)
    IF_TRIANGLE(&it_triangle,) IF_CIRCLE(&it_circle,) IF_RECT(&it_rect,) IF_SQUARE(&it_squareshape,) IF_TRAP(&it_trap,) IF_SPHERE(&it_sphere,) IF_CYL(&it_cyl,) IF_CONE(&it_cone,)
    IF_CUBE(&it_cube,) IF_BOX(&it_box,) IF_POLYGON(&it_polygon,) IF_PAND(&it_pand,) IF_POR(&it_por,)
    IF_ELLIPSE(&it_ellipse,) IF_HYPERBOLA(&it_hyperbola,)
    &it_deriv, &it_deriv_at, &it_integral, &it_limit, IF_TANGENT(&it_tangent,) IF_NORMAL(&it_normal,) IF_CRITICAL(&it_critical,) IF_EXTREMA(&it_extrema,) IF_INFLECT(&it_inflect,) IF_IMPLICIT(&it_implicit,) IF_INCREASING(&it_increasing,) IF_TAYLOR(&it_taylor,)
    IF_AVERAGE(&it_average,) IF_AREA(&it_area,) IF_MVT(&it_mvt,) IF_CONTINUOUS(&it_continuous,) IF_VOLUME(&it_volume,) IF_ABSOLUTE(&it_absolute,) IF_INITIAL(&it_initial,) IF_RIEMANN(&it_riemann,) IF_LINEAR(&it_linear,) IF_NEWTON(&it_newton,) IF_DEFINITION(&it_definition,) IF_DELTA(&it_differential,) IF_ARCLENGTH(&it_arclength,) IF_SURFACE(&it_surface,) IF_TOINT(&it_toint,) IF_TOSUM(&it_tosum,) IF_GIVEN(&it_given,)
    &it_id_basic, &it_id_trig, &it_id_hyp, &it_id_cplx, &it_id_tconst, &it_id_iconst, &it_clear, &it_steps
};
const unsigned catalog_count = sizeof catalog / sizeof catalog[0];

#define FOLDER(key, name, list) { key, name, list, sizeof list / sizeof list[0] }
#define SUBFOLDER(item, folder, label, list) \
    static const folder_t folder = FOLDER(NULL, label, list); \
    static const item_t item = { label, NULL, ITEM_FOLDER, NULL, HAVE_YES, NULL, NULL, &folder };

static const item_t *const fn_info[] = { &it_asym, &it_domain, IF_RANGE(&it_range,) };
static const item_t *const lines[] = { IF_SLOPE(&it_slope,) IF_DIST(&it_dist,) IF_MID(&it_mid,) IF_PAR(&it_par,) IF_PERP(&it_perp,) };
static const item_t *const shapes[] = { IF_TRIANGLE(&it_triangle,) IF_CIRCLE(&it_circle,) IF_RECT(&it_rect,) IF_SQUARE(&it_squareshape,) IF_TRAP(&it_trap,) IF_POLYGON(&it_polygon,) };
static const item_t *const solids[] = { IF_SPHERE(&it_sphere,) IF_CYL(&it_cyl,) IF_CONE(&it_cone,) IF_CUBE(&it_cube,) IF_BOX(&it_box,) };
static const item_t *const conics[] = { IF_ELLIPSE(&it_ellipse,) IF_HYPERBOLA(&it_hyperbola,) };
static const item_t *const prob[] = { IF_PAND(&it_pand,) IF_POR(&it_por,) };
static const item_t *const applied[] = { IF_AVERAGE(&it_average,) IF_AREA(&it_area,) IF_MVT(&it_mvt,) IF_CONTINUOUS(&it_continuous,) IF_VOLUME(&it_volume,) IF_ABSOLUTE(&it_absolute,) IF_INITIAL(&it_initial,) IF_RIEMANN(&it_riemann,) IF_LINEAR(&it_linear,) IF_NEWTON(&it_newton,) IF_DEFINITION(&it_definition,) IF_DELTA(&it_differential,) IF_ARCLENGTH(&it_arclength,) IF_SURFACE(&it_surface,) IF_TOINT(&it_toint,) IF_TOSUM(&it_tosum,) IF_GIVEN(&it_given,) };

SUBFOLDER(it_fn_info, fn_info_folder, "Function info", fn_info)
SUBFOLDER(it_lines, lines_folder, "Lines", lines)
SUBFOLDER(it_shapes, shapes_folder, "Shapes", shapes)
SUBFOLDER(it_solids, solids_folder, "Solids", solids)
SUBFOLDER(it_conics, conics_folder, "Conics", conics)
SUBFOLDER(it_prob, prob_folder, "Probability", prob)
SUBFOLDER(it_applied, applied_folder, "Applications", applied)

static const item_t *const algebra[] = {
    &it_expand, &it_factor, &it_solve, &it_system, &it_roots, IF_FROMROOTS(&it_fromroots,) IF_INVERSE(&it_inverse,) IF_APART(&it_apart,) IF_DIVIDE(&it_polydiv,) IF_SUM(&it_sum,) IF_PRODUCT(&it_product,) IF_RADIUS(&it_radius,) IF_SUBST(&it_subst,) &it_evaluate,
    &it_fn_info, &it_lines, &it_shapes, &it_solids, &it_conics, &it_prob,
    IF_DISCRIMINANT(&it_discr,) IF_PARABOLA(&it_parabola,) /* last so the letters of the rows above stay put */
};
static const item_t *const calculus[] = {
    &it_deriv, &it_deriv_at, &it_integral, &it_limit, IF_TANGENT(&it_tangent,) IF_NORMAL(&it_normal,) IF_CRITICAL(&it_critical,) IF_EXTREMA(&it_extrema,) IF_INFLECT(&it_inflect,) IF_IMPLICIT(&it_implicit,) IF_INCREASING(&it_increasing,) IF_TAYLOR(&it_taylor,)
    &it_applied
};
static const item_t *const functions[] = {
    &it_sin, &it_cos, &it_tan, &it_asin, &it_acos, &it_atan, &it_cot, &it_sec, &it_csc, &it_acot, &it_asec, &it_acsc,
    &it_sinh, &it_cosh, &it_tanh, &it_asinh, &it_acosh, &it_atanh,
    &it_ln, &it_log, &it_logb, &it_exp, &it_pow10, &it_abs, &it_fact, &it_int,
    &it_gcd, &it_lcm, &it_ncr, &it_npr, IF_AMPLITUDE(&it_amplitude,)
    &it_floor, &it_ceil, &it_round, &it_sign, &it_mod, &it_min, &it_max, &it_binomial, &it_conj, &it_re, &it_im, &it_arg
};
static const item_t *const templates[] = {
    &it_frac, &it_power, &it_sqrt, &it_cbrt, &it_nroot, &it_abs, &it_logb, &it_parens,
    &it_pi, &it_e, &it_i, &it_theta, IF_PIECEWISE(&it_piecewise,) &it_inf,
    &it_integral, &it_limit, IF_SUM(&it_sum,) IF_PRODUCT(&it_product,) &it_deriv, &it_deriv_at
};
static const item_t *const tools[] = {
    &it_steps, &it_id_basic, &it_id_trig, &it_id_hyp, &it_id_cplx, &it_id_tconst, &it_id_iconst,
    &it_clear
};

const folder_t folders[FOLDER_COUNT] = {
    FOLDER("y=",     "Algebra",   algebra),
    FOLDER("window", "Calculus",  calculus),
    FOLDER("zoom",   "Functions", functions),
    FOLDER("trace",  "Templates", templates),
    FOLDER("graph",  "Tools",     tools)
};

/* the nspire's [menu]: the five as one numbered list, each opening like a subfolder */
#define TOP(n) { folders[n].name, NULL, ITEM_FOLDER, NULL, HAVE_YES, NULL, NULL, &folders[n] }
static const item_t top_items[FOLDER_COUNT] = { TOP(0), TOP(1), TOP(2), TOP(3), TOP(4) };
static const item_t *const top_list[FOLDER_COUNT] = { &top_items[0], &top_items[1], &top_items[2], &top_items[3], &top_items[4] };
const folder_t menu_top_folder = FOLDER(NULL, "Menu", top_list);
