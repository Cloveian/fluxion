#ifndef CAS_H_
#define CAS_H_

#include "../ast.h"
#include "../trace.h"
#include "derivative.h"

/*
    Changes ast to a form we work with in the simpilfier.

    Reduces every number node to numerator integer / denominator integer
    Changes all roots to powers.
    Expands (AB)^5 to A^5 * B^5

    Generally speaking, this should be included in every simplify() call
*/
#define SIMP_NORMALIZE                  (1u << 0u)
/*
    Flattens multiplication and addition nodes
    Also changes a multiplication or addition node with only one child
    into just that one child.
*/
#define SIMP_COMMUTATIVE                (1u << 1u)
/*
    Simplifies rational functions.
    A/B/C/D becomes A/(BCD)
*/
#define SIMP_RATIONAL                   (1u << 2u)
/*
    Simply executes eval() on the node which will evaluate all constant
    expressions like 5 + 5 to 10.
*/
#define SIMP_EVAL                       (1u << 3u)
/*
    Change A + A to 2A
    Change A*A to A^2
    Change A_A to 0
*/
#define SIMP_LIKE_TERMS                 (1u << 4u)
/*
    Change derivative nodes to their evaluated derivative
    sin(X) + deriv(X^2,X,2) becomes sin(X) + 4
*/
#define SIMP_DERIV                      (1u << 5u)
/*
    Simplifies inverses like sin(asin(X)) = X
    as well as log identities
*/
#define SIMP_ID_GENERAL                 (1u << 6u)
/*
    Simplifies trig identities like sin(X)^2 + cos(X)^2 = 1

    ANY SIMP_ID WILL AUTOMATICALLY SET THE EVAL FLAG, COMMUTATIVE FLAG, AND THE SIMPLIFY LIKE TERMS FLAG
    ANY SIMP_ID WILL ALSO CALL TO EXPAND() AND FACTOR()
*/
#define SIMP_ID_TRIG                    (1u << 7u)
/*
    Simplifies trig constants like sin(pi/4) = sqrt(2)/2

    ANY SIMP_ID WILL AUTOMATICALLY SET THE EVAL FLAG, COMMUTATIVE FLAG, AND THE SIMPLIFY LIKE TERMS FLAG
    ANY SIMP_ID WILL ALSO CALL TO EXPAND() AND FACTOR()
*/
#define SIMP_ID_TRIG_CONSTANTS          (1u << 8u)
/*
    Simplifies inverse trig constants like atan(sqrt(3)) = pi/3

    ANY SIMP_ID WILL AUTOMATICALLY SET THE EVAL FLAG, COMMUTATIVE FLAG, AND THE SIMPLIFY LIKE TERMS FLAG
    ANY SIMP_ID WILL ALSO CALL TO EXPAND() AND FACTOR()
*/
#define SIMP_ID_TRIG_INV_CONSTANTS      (1u << 9u)
/*
    Simplifies hyperbolic identities like sinh(X)/cosh(X) = tanh(X)

    ANY SIMP_ID WILL AUTOMATICALLY SET THE EVAL FLAG, COMMUTATIVE FLAG, AND THE SIMPLIFY LIKE TERMS FLAG
    ANY SIMP_ID WILL ALSO CALL TO EXPAND() AND FACTOR()
*/
#define SIMP_ID_HYPERBOLIC              (1u << 10u)
/*
    Simplifies complex functins like sin(z) and ln(z)

    ANY SIMP_ID WILL AUTOMATICALLY SET THE EVAL FLAG, COMMUTATIVE FLAG, AND THE SIMPLIFY LIKE TERMS FLAG
    ANY SIMP_ID WILL ALSO CALL TO EXPAND() AND FACTOR()
*/
#define SIMP_ID_COMPLEX                 (1u << 11u)
/*
    Simplify all identities

    ANY SIMP_ID WILL AUTOMATICALLY SET THE EVAL FLAG, COMMUTATIVE FLAG, AND THE SIMPLIFY LIKE TERMS FLAG
    ANY SIMP_ID WILL ALSO CALL TO EXPAND() AND FACTOR()
*/
#define SIMP_ID_ALL                     (SIMP_ID_GENERAL | SIMP_ID_TRIG | SIMP_ID_TRIG_CONSTANTS | SIMP_ID_TRIG_INV_CONSTANTS | SIMP_ID_HYPERBOLIC | SIMP_ID_COMPLEX)

#define SIMP_ALL                        (0xFFFFu)

/*
    Fluxion: cancelling. while it works, the engine calls pcas_poll (if not NULL)
    now and then; the caller can draw a busy sign there, and returns true to stop.
    then pcas_cancelled is set, every loop and entry point returns early, and the
    tree is left valid but unfinished: throw the answer away. the caller clears
    pcas_cancelled before the next run. pcas_check() polls and says whether to stop.
*/
extern bool (*pcas_poll)(void);
extern bool pcas_cancelled;
bool pcas_check(void);

/*Fluxion: pcas_check() calls since the caller last zeroed it. same count for the same input on every machine, so it's the unit for cost estimates*/
extern unsigned long pcas_work;

/*Simplifies ast. Returns true if changed*/
bool simplify(pcas_ast_t *e, unsigned short flags);

/*
    Order multiplication and division.
    Change XAZ to AXZ and 1+sin(X)ZA5 to 5AZsin(X)+1
    Rationalize denominators.
    Change powers to roots.
    Combine a^5b^5 to (ab)^5.


*/
/*Order multiplication and division. Change XAZ to AXZ and 1+sin(X)ZA5 to 5AZsin(X)+1*/
#define CANONICAL_SORT                  (1u << 0u)
/*Rationalize denominators*/
#define CANONICAL_RATIONALIZE           (1u << 1u)
/*Change X^(1/2) to sqrt(X)*/
#define CANONICAL_POWERS_TO_ROOTS       (1u << 2u)
/*Combine a^5b^5 to (ab)^5.*/
#define CANONICAL_COMBINE_POWERS        (1u << 3u)
#define CANONICAL_ALL                   (0xFFu)
/*
    Use only when exporting and do not plan to simplify again
    or execute any other function on ast. Messes up all other algorithms.

    Sorting for addition and multiplication is insertion sort, but recursive so kinda expensive
*/
bool simplify_canonical_form(pcas_ast_t *e, unsigned char flags);
/*Fluxion: AA to A^(1+1) everywhere in e, SIMP_LIKE_TERMS for products*/
bool simplify_like_terms_multiplication(pcas_ast_t *e);
/*Fluxion: SIMP_RATIONAL on its own, (A/B)/C to A/(BC) and A(B/C) to AB/C*/
bool simplify_rational(pcas_ast_t *e);

/*Factor A + A to A(1 + 1) where at least one part of the
resulting multiplication can be evauated numerically*/
#define FAC_SIMPLE_ADDITION_EVALUATEABLE    (1u << 0u)
/*Factor A^3+AX to A(A^2+X)*/
#define FAC_SIMPLE_ADDITION_NONEVALUATEABLE (1u << 1u)
/*Factor  x^2 - 1 to (x-1)(x+1)*/
#define FAC_POLYNOMIAL                      (1u << 2u)
#define FAC_ALL                             0xFF

bool factor(pcas_ast_t *e, unsigned char flags);
/*Fluxion: light simplify, factor, light simplify. true for a number, the caller skips the canonical form then*/
bool factor_command(pcas_ast_t *e);

/*Fluxion: in every fraction, factors the top and bottom (FAC_POLYNOMIAL) and
cancels what they share: (X^2_1)/(X_1) = (X+1). call before simplify(), which
splits fractions apart.*/
bool cancel_fractions(pcas_ast_t *e);

/*Fluxion: every sum with a fraction in it becomes one fraction over the lcm of the
denominators, common factors cancelled: 1/X+1 = (X+1)/X. top and bottom expanded, or
factored if factored is true. call after simplify(), which would split it again.*/
bool comdenom(pcas_ast_t *e, bool factored);

/*EVAL_DISTRIBUTE_NUMBERS, EVAL_DISTRIBUTE_MULTIPLICATION, EVAL_DISTRIBUTE_ADDITION, EVAL_EXPAND_POWERS*/

/*Expand 2(A+B) to 2A + 2B or -(A+B) to -1*A + -1*B*/
#define EXP_DISTRIB_NUMBERS        (1u << 0u)
/*Expand any f(x)*g(x)*(A+B) to  f(x)g(x)A + f(x)g(x)B*/
#define EXP_DISTRIB_MULTIPLICATION (1u << 1u)
/*Expand (AB)/2 to (1/2)AB and (A+B)/2 to 1/2A + 1/2B*/
#define EXP_DISTRIB_DIVISION       (1u << 2u)
/*Expand (A+B)(C+D) to AC+AD+BC+BD */
#define EXP_DISTRIB_ADDITION       (1u << 3u)
/*Distribute (AB)^2 to A^2B^2 and (1/A)^2 to (1^2/A^2)*/
#define EXP_DISTRIB_POWERS         (1u << 4u)
/*Expand (A+B)^2 to A^2 + 2AB + B^2 */
#define EXP_EXPAND_POWERS          (1u << 5u)
#define EXP_COLLECT_TERMS          (1u << 6u) /*Fluxion: collects as it goes so (X+1)^n doesn't build 2^n terms first, see _expand*/
#define EXP_ALL                    0xFF

bool expand(pcas_ast_t *e, unsigned char flags);

/*Fluxion: (A+B)^n is only multiplied out up to this n*/
#define EXPAND_MAX_POWER 64

/*Fluxion: multiplies out the polynomial parts of e as flat coefficient rows
  (cas/poly.c). expand() calls it first, true if anything changed*/
bool poly_expand(pcas_ast_t *e);
/*Fluxion: top/bot by long division, the quotient only (new tree), *exact says the
  remainder was 0. both have to be polynomials in just var with number coefficients,
  NULL otherwise*/
pcas_ast_t *poly_quotient(pcas_ast_t *top, pcas_ast_t *bot, Symbol var, bool *exact);
/*Fluxion: what's left of top after the same *dih*vision (new tree). bot just var, top
  can have other letters too, NULL when either isn't a polynomial*/
pcas_ast_t *poly_remainder(pcas_ast_t *top, pcas_ast_t *bot, Symbol var);

/*Evaluates identities that are too basic to put in identities.c*/
#define EVAL_BASIC_IDENTITIES   (1u << 0u)
/*Evaluates addition and multiplication of constants*/
#define EVAL_COMMUTATIVE        (1u << 1u)
/*Evaluates 4/2 to 2 and 15/20 to 3/4*/
#define EVAL_DIVISION           (1u << 2u)
/*Evaluates a^b if a <= 10 and b <= 10*/
#define EVAL_POWERS_SMALL       (1u << 3u)
#define EVAL_POWERS_FULL        (1u << 4u)
/*Fluxion: a^b when bits of a times b is 64 or less (POWER_FIT_BITS)*/
#define EVAL_POWERS_FIT         (1u << 9u)
/*Evaluates int(5.5) = 5*/
#define EVAL_INT                (1u << 5u)
/*Evaluates absolute value of strictly real constants*/
#define EVAL_ABS                (1u << 6u)
/*Evaluates X! where X <= 10*/
#define EVAL_FACTORIAL_SMALL    (1u << 7u)
#define EVAL_FACTORIAL_FULL     (1u << 8u)
/*Things that can be computed in a reasonable amount of time*/
#define EVAL_EASY               (EVAL_BASIC_IDENTITIES | EVAL_COMMUTATIVE | EVAL_DIVISION | EVAL_INT | EVAL_ABS | EVAL_POWERS_SMALL | EVAL_FACTORIAL_SMALL)
/*Things that take a lot of computation to compute*/
#define EVAL_HARD               (EVAL_POWERS_FULL | EVAL_FACTORIAL_FULL)
#define EVAL_ALL                0xFFFF

/*Evaluates constants such as 5+5 or 6^5. Also implements basic identities
such as 1A = A, A + 0 = A. Returns true if the ast was changed.*/
bool eval(pcas_ast_t *e, unsigned short flags);

/*
    Fluxion: solves e = 0 for var, over the reals (cas/solve.c).
    out is SOLVE_MAX pointers, all NULL. returns how many solutions it put there
    (0 = none), SOLVE_ALL if every value is one, or SOLVE_UNKNOWN if it can't solve
    it. caller frees the solutions.
*/
#define SOLVE_MAX       32
#define SOLVE_ALL       (-1)
#define SOLVE_UNKNOWN   (-2)
int solve(pcas_ast_t *e, Symbol var, pcas_ast_t **out);
/*Fluxion: solve() with the complex roots of quadratics too. the app wants them, asym and friends don't*/
int solve_ex(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex);
/*Fluxion: real roots of e = 0 by sign changes, up to max in out, about 6 digits (numsolve.c). the last resort after solve gives up. -1 when e can't be worked out as numbers (another letter), 0 when it found none*/
int solve_numeric(pcas_ast_t *e, Symbol var, double *out, int max);
/*Fluxion: integral(f, x, a, b) with numbers for a and b, by Romberg to about 6 digits. false when an end or a point on the way isn't a real number, or it doesn't settle (numsolve.c)*/
bool integral_numeric(pcas_ast_t *I, double *out);
/*Fluxion: the other children of e, copied, as a sum or a product of op (solve.c, layers.c)*/
pcas_ast_t *rest_of(pcas_ast_t *e, pcas_ast_t *skip, OperatorType op);
/*Fluxion: rest_of under e's own operator, a lone one is just itself (solve.c)*/
pcas_ast_t *others(pcas_ast_t *e, pcas_ast_t *in);
/*Fluxion: e is a whole number that fits n*/
bool whole_number(pcas_ast_t *e, mp_small *n);

/*Fluxion: the trig families solve() gives (pi/6 + 2 pi n) turned into the ones
  from 0 up to hi, which is 2pi, or 360 in degrees. small integers go in for n
  and what lands in range stays, sorted. roots without an n pass through. the
  array is rewritten in place, returns the new count*/
int solve_in_range(pcas_ast_t **roots, int n, pcas_ast_t *hi);
/*Fluxion: k pi n, the integer the trig families add (n is the letter n)*/
pcas_ast_t *turns_of(int k);
/*Fluxion: e as a decimal, one NUMBER node (a new tree), NULL with a letter left.
what solve and system sort their roots by*/
pcas_ast_t *approx_number(pcas_ast_t *e);
/*Fluxion: the same as a double, false when it isn't a plain real number (pi/2 + pi n, i)*/
bool approx_double(pcas_ast_t *e, double *v);
/*Fluxion: every a/b of two numbers in e becomes the one rational, in place (simplify.c). true when something folded*/
bool fold_number_divs(pcas_ast_t *e);
/*Fluxion: e is (1/2)pi, where acos(0) lands (solve.c)*/
bool is_half_pi(pcas_ast_t *e);
/*Fluxion: the 1/2 of (1/2)x goes under a bar, x/2, in place, one bar per product (simplify.c). true when something moved*/
bool fractions_to_bars(pcas_ast_t *e);
bool fractions_to_bars_text(pcas_ast_t *e);
/*Fluxion: p/q of an exact number, or of a/b over two whole numbers, false when it doesn't fit (simplify.c)*/
bool fraction_ints(pcas_ast_t *e, mp_small *p, mp_small *q);
/*Fluxion: is the symbol s anywhere in e*/
bool has_symbol(const pcas_ast_t *e, Symbol s);
/*Fluxion: the operator op anywhere in e (limit/far.c)*/
bool has_operator(pcas_ast_t *e, OperatorType op);
/*Fluxion: e has at most *room nodes, counted down as it goes (limit/far.c, integrate/definite.c)*/
bool nodes_within(pcas_ast_t *e, int *room);
/*Fluxion: sinh, cosh and tanh as e powers, in place (integrate.c)*/
void hyper_to_exp(pcas_ast_t *e);
/*Fluxion: sin(kx) and friends, k 2 to 4, as sin(x) and cos(x), in place (integrate.c)*/
void open_multiples(pcas_ast_t *e, pcas_ast_t *x);
/*Fluxion: the trig of angle g in e as a fraction in t = tan(g/2), in place. false when e has anything else with x in it (integrate.c)*/
bool half_tangent(pcas_ast_t *e, pcas_ast_t *g, pcas_ast_t *t, pcas_ast_t *x);
/*Fluxion: some bottom in e (a/b or b^-k with var in it) is 0 at root, any bottom with var in it when root is NULL (solve.c)*/
bool bottom_zero(pcas_ast_t *e, Symbol var, pcas_ast_t *root);
/*Fluxion: out[0..n) smallest first by the decimal, ones without one stay put (solve.c)*/
void sort_roots(pcas_ast_t **out, int n);

/*
    Fluxion: the decimal form (cas/approx.c). every part without variables that
    isn't a number yet (pi, e, roots, ln, trig in radians, ...) becomes a number
    as close as a float (about 7 digits). exact numbers stay exact. follow with simplify() to
    combine them: 2sqrt(2)X -> 2.82843X.
*/
bool approx(pcas_ast_t *e);
/*Fluxion: e as a float straight off the tree, no simplify. false with a letter left or where it isn't real, sqrt(-1)*/
bool approx_float(pcas_ast_t *e, double *x);
/*Fluxion: e with x = pt as a float (integrate.c, numsolve.c)*/
bool float_at(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t *pt, double *v);
/*Fluxion: the same with x as a double, false for a pole or a non-real (numsolve.c, core/commands/applied.c)*/
bool number_at(pcas_ast_t *e, pcas_ast_t *var, double x, double *v);
/*Fluxion: f in the letter x defined the whole way from pa to pb (integrate.c). false for a hole or a bound in between, or when that can't be told*/
bool defined_across(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb);
/*Fluxion: the same over the complex numbers, principal powers and roots. for checking a complex root*/
bool approx_complex(pcas_ast_t *e, double *re, double *im);

/*Fluxion: r as a decimal with digits significant digits: 1.25, 0.333333, 2.28892E7.
plain from 0.001 up to 10^digits. buf needs digits + 10 chars*/
void approx_format(mp_rat r, int digits, char *buf);
/*Fluxion: z as a float. the app's numval.c reads numbers with it too*/
float approx_int(mp_int z);
double approx_ratio(mp_int a, mp_int b);

/*Replaces all instances of from ast to to ast in e*/
bool substitute(pcas_ast_t *e, pcas_ast_t *from, pcas_ast_t *to);
/*Fluxion: every limit(f,x,a) node in e worked out, SIMP_DERIV runs it. one it can't do stays a limit, dne when the whole input has none*/
bool eval_limit_nodes(pcas_ast_t *e);
/*Fluxion: limit(f,x,a,1) / -1 is from the right / left. 0 for both, 2 for a 4th argument that isn't one of those*/
int limit_side(pcas_ast_t *e);
/*Fluxion: every integral(f,x) and integral(f,x,a,b) node in e worked out (cas/integrate.c). one with no rule stays an integral*/
bool eval_integral_nodes(pcas_ast_t *e);

/*Returns the greatest common divisor of two expressions.
gcd(X(X+1)^2, AX) = X 
gcd(6AX, 10X) = 2X*/
pcas_ast_t *gcd(pcas_ast_t *a, pcas_ast_t *b);

/*Fluxion: a/g already simplified, when both are a whole number times letters to whole powers,
g's number is positive and it divides. NULL otherwise. compare() uses it to skip a simplify per sorted pair*/
pcas_ast_t *gm_div(pcas_ast_t *a, pcas_ast_t *g);

/*Fluxion: where two terms go in a sum, most letters (powers counted) first, then more of the
earlier letter, then their other factors. false when neither has letters or past
GM_MAX. the gcd and *dih*vide way alone went round forever on XY^2Z^3+Y^2Z^2/2-XY-3XZ/4-1*/
bool gm_order(pcas_ast_t *a, pcas_ast_t *b, int *val);

/*Fluxion: gcd of two plain integers, signs dropped*/
long gcd_small(long a, long b);

/*Fluxion: z becomes its kth root, only if it's exact (z >= 0)*/
bool int_root(mp_int z, mp_small k);
/*Fluxion: a number node for z, new*/
pcas_ast_t *int_number(mp_int z);
/*Fluxion: a number, or a number over a number, as one new fraction. NULL for anything else*/
mp_rat pow_value(pcas_ast_t *p);

/*Helper functions*/

/*Cleanup a. Copy a to b and cleanup b.*/
void replace_node(pcas_ast_t *a, pcas_ast_t *b);

/*Returns true if the node has an imaginary node.*/
bool has_imaginary_node(pcas_ast_t *e);

/*Returns true if the node is being multiplied by at least one negative or is already a negative number node.
The node must be completely simplified for this to work, because it does not detect
multiplying by more than one negative to make a positive. */
bool is_negative_for_sure(pcas_ast_t *a);

/*Fluxion: a whole number node, an even one*/
bool is_whole_node(pcas_ast_t *e);
bool is_even_node(pcas_ast_t *e);

/*Fluxion: a number over 0, pi, e, or those to a number's power. false just means not known*/
bool known_positive(pcas_ast_t *c);

/*Returns true if changed. Expects completely simplified. Removes the negative in the multiplier or number.*/
bool absolute_val(pcas_ast_t *e);

/*Fluxion: degree mode (cas/degrees.c). gives back the tree to use, which is a new
root when the whole thing was an inverse trig*/
pcas_ast_t *degrees_in(pcas_ast_t *e);
/*Fluxion: after simplify, takes the pi/180 back out of trig arguments that stayed symbolic*/
void degrees_out(pcas_ast_t *e);

/*Fluxion: holes and asymptotes of f in var (cas/asym.c). holes and vert are the
  x values, sorted, horiz is the y of the horizontal one or NULL for none. false
  when a zero of the bottom couldn't be found, then out is empty. slant is the y
  of the slant one (top one degree higher), NULL for none, horiz is NULL then.
  a function that isn't a polynomial fraction (9e^x/(e^x-5)) can head somewhere else
  at each end: horiz when they match, else left (x to -inf) and right, NULL for an end
  that goes nowhere or didn't come out. sqrt(x^2+4x) follows x + 2 to the right and
  -x - 2 to the left, slant is the left one then and slant2 the right*/
typedef struct {
    pcas_ast_t *holes[SOLVE_MAX], *vert[SOLVE_MAX], *horiz, *slant, *slant2, *left, *right;
    int nholes, nvert;
} asym_t;
bool asym(pcas_ast_t *f, Symbol var, asym_t *out);
void asym_free(asym_t *a);
/*Fluxion: the horizontal ends as a list, horiz or left then right. out has room for 2, gives how many*/
int asym_ends(const asym_t *a, pcas_ast_t **out);

/*Fluxion: where f is defined in var, over the reals (cas/domain.c). lower and
  upper are the bounds (NULL for none, open = the bound itself is out), holes are
  the single x values out on top of that, smallest first, tan's as pi/2 + pi n.
  partial when a root or log had something in it that isn't linear, there may be
  more out than this. empty when the bounds cross (or meet with one open), no x at
  all, the bounds stay and the holes go. false when nothing at all is defined
  (1/(x-x)) or cancelled*/
typedef struct {
    pcas_ast_t *holes[SOLVE_MAX];
    int nholes;
    pcas_ast_t *lower, *upper;
    bool lower_open, upper_open;
    bool partial;
    bool empty;
} domain_t;
bool domain(pcas_ast_t *f, Symbol var, domain_t *out);
void domain_free(domain_t *d);

/*Fluxion: systems (cas/system.c). n expressions that are = 0, in the n vars.
  linear ones by elimination, two nonlinear ones in two letters by substitution,
  real only. out[k][i] gets the value of vars[i] in solution set k (all NULL going
  in). returns how many sets (a linear one has 1), sorted by the first var, or 0
  for no solution, SOLVE_ALL when there's infinitely many, SOLVE_UNKNOWN when it
  can't solve those or something gave up*/
#define SYSTEM_MAX 6
#define SYSTEM_SETS 6
int solve_system(pcas_ast_t **eqs, int n, const Symbol *vars, pcas_ast_t *out[][SYSTEM_MAX]);
/*Fluxion: one equation (= 0) as coefficients in vars[0..n) and the right side, ax + by = c. false if it isn't linear*/
bool system_row(pcas_ast_t *eq, int n, const Symbol *vars, pcas_ast_t **row, pcas_ast_t **rhs);

/*Fluxion: degree of e (simplified and expanded) as a polynomial in var, -1 if it
  isn't one. the leading coefficient goes in *lead if that's not NULL (new tree)*/
int poly_degree(pcas_ast_t *e, Symbol var, pcas_ast_t **lead);
/*Fluxion: a letter A to Z other than var somewhere in e*/
bool has_other_letter(pcas_ast_t *e, Symbol var);
/*Fluxion: the same, and c[0] + c[1]var + c[2]var^2 into c (new trees, NULL for 0, all NULL at -1). higher terms are left out*/
int poly_coefs(pcas_ast_t *e, Symbol var, pcas_ast_t *c[3]);

/*Fluxion: top/bottom as A1/(x-r1) + A2/(x-r2) + ... when the bottom has *dih*stinct rational roots and the top is a lower degree, new. NULL when it isn't (integrate.c, apart( uses it too)*/
pcas_ast_t *partial_sum(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var);
/*Fluxion: the same for repeated roots and quadrattic factors, (x+1)^2 and x^2+1 in the bottom, up to 6 in degree. new, NULL when it isn't one*/
pcas_ast_t *partial_general(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var, bool single);
/*Fluxion: the parts of partial_sum a steps page walks through. partial_roots gives the n roots of bottom (new trees) and its lead, 0 when partial_sum would say NULL. cover_up gives the top at root i and the bottom's other factors there, both new and not simplified*/
int partial_roots(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var, pcas_ast_t *roots[SOLVE_MAX], pcas_ast_t **lead);
void cover_up(pcas_ast_t *top, pcas_ast_t *lead, pcas_ast_t *roots[], int n, int i, pcas_ast_t *x, pcas_ast_t **num, pcas_ast_t **den);

/*Fluxion: int (floor), ceil, round, sign, mod, min, max, conj, re, im and arg worked out when their arguments are numbers (cas/evalfn.c). true if e changed*/
bool eval_function(pcas_ast_t *e, unsigned short flags);

/*Fluxion: left rel right (rel is = < > l for <= and g for >=) true for every value of its letters (truth.c). algebra first, then a counterexample for false, and all the sample points agreeing is only a numeric yes (route says so). TRUTH_UNKNOWN when neither works*/
#define TRUTH_TRUE 1
#define TRUTH_FALSE 0
#define TRUTH_UNKNOWN (-1)
typedef struct {
    const char *route; /*how it was decided, "simplify" or "counterexample"*/
    int points; /*sample points that agreed, for a numeric yes*/
    int nvars;
    Symbol var[3]; /*the letters a counterexample is for, and what each one is: num/den*/
    int num[3], den[3];
} truth_t;
int truth_of(pcas_ast_t *left, pcas_ast_t *right, char rel, truth_t *t);

#endif