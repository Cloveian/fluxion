#ifndef FACTOR_SHARED_H
#define FACTOR_SHARED_H

#include "../cas.h"

#include <string.h>

/* what more than one file in here uses, the rest is in cas.h. factor_ prefix cuz the engine is one C namespace */

/*Fluxion: the fast gcd for monomials, a wole number times letters to whole powers. the
general one recurses with a simplify at every step*/
#define GM_MAX 8

typedef struct {
    pcas_ast_t *num; /*NULL is 1*/
    Symbol sym[GM_MAX];
    mp_small pow[GM_MAX];
    int count;
} gm_t;

int compare(pcas_ast_t *a, pcas_ast_t *b, bool add); /*simplify.c, not in cas.h since domain.c has its own*/

/*a term of a sum as its letters and the factors that aren't (sin(x), pi, sqrt(2), x+1)*/
typedef struct {
    gm_t m;
    pcas_ast_t *rest[GM_MAX];
    int nrest;
} gm_split_t;

/*
    Fluxion: polynomial factoring (FAC_POLYNOMIAL).

    a polynomial in one variable with rational coefficients is factored over the
    rationals, like the nspire's factor(): the number in front, the lowest power
    of the variable, then (qX - p) for every rational root p/q (rational root
    theorem). a part with no rational roots (X^2 + 1, X^2 - 2) is left as it is.
*/

#define POLY_MAX_DEGREE 32

/*roots are only searched for when the lowest and highest coefficients are at
most this, so listing their divisors stays quick on the calculator*/
#define POLY_MAX_ROOT_SEARCH 1000000L
#define POLY_MAX_DIVISORS 240   /*the most any number up to 1000000 has*/

/*all of the working state, on the heap: on the eZ80, a stack frame over 127
bytes makes every access to it several instructions long (this was 10 KB of
code with the arrays as locals)*/
typedef struct {
    Symbol var;
    int deg;
    mp_int c[POLY_MAX_DEGREE + 1];      /*c[i] is the coefficient of var^i*/
    mp_rat rc[POLY_MAX_DEGREE + 1];     /*while reading: the same, as fractions*/
    mp_rat scale;                       /*the number in front*/
    int low;                            /*the power of var taken out*/

    int found;                          /*roots p/q found, and how many times each*/
    mp_small fp[POLY_MAX_DEGREE], fq[POLY_MAX_DEGREE];
    int mult[POLY_MAX_DEGREE];
    int fk[POLY_MAX_DEGREE];            /*1 for qX - p, 2 for qX^2 - p*/

    int cyc[POLY_MAX_DEGREE], ncyc;     /*cyclotomic factors taken out, the d of each Phi_d (x^4 - x^2 + 1 is 12)*/

    mp_small dp[POLY_MAX_DIVISORS], dq[POLY_MAX_DIVISORS];
    mp_int tmp[3];
} poly_t;

/*Fluxion: the textbook ones with more than one letter, a^2_b^2, a^2+-2ab+b^2 and a^3+-b^3,
a and b a number times letters. poly_factor() only knows one letter and the gcd pairing
turns X^2+2XY+Y^2 into X^2+Y(2X+Y), so these get a look first*/
#define PAT_VARS 8
#define PAT_MAX_POWER 1000

typedef struct {
    mp_rat c;
    int x[PAT_VARS]; /*power of each letter in pat_vars_t*/
} mono_t;

typedef struct {
    Symbol sym[PAT_VARS];
    int n;
} pat_vars_t;

pcas_ast_t *factor_gcd_add(pcas_ast_t *add, pcas_ast_t *b);
pcas_ast_t *factor_gcd_body(pcas_ast_t *a, pcas_ast_t *b);
unsigned long factor_letters(pcas_ast_t *e);
bool factor_gm_read(pcas_ast_t *e, gm_t *m);
unsigned long factor_mono_sig(pcas_ast_t *e);
bool factor_gm_same_letters(gm_t *a, gm_t *b);
pcas_ast_t *factor_gm_gcd(gm_t *a, gm_t *b);
pcas_ast_t *factor_root_as_pow(pcas_ast_t *e);
bool factor_take_common(pcas_ast_t *e);
bool factor_take_pairs(pcas_ast_t *e);
bool factor_addition(pcas_ast_t *e, unsigned char flags);
void factor_poly_free(poly_t *p);
bool factor_one_letter_poly(pcas_ast_t *e);
pcas_ast_t *factor_power_or_self(pcas_ast_t *e, int n);
bool factor_factor_polynomial(pcas_ast_t *e);
bool factor_opposite(pcas_ast_t *a, pcas_ast_t *b);
bool factor_factor_patterns(pcas_ast_t *e);

#endif
