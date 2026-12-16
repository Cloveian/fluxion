#include "shared.h"

/*2atan(t) as a/b pi when b <= 12, else NULL. 1e-6 since approx_double is ~1e-7 off*/
static pcas_ast_t *atan_pi_multiple(double t) {
    double q = 2 * atan(t) / 3.14159265358979;
    int d;

    for(d = 1; d <= 12 && fabs(q * d - floor(q * d + 0.5)) > 1e-6; d++)
        ;
    if(d > 12)
        return NULL;
    return ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt((long)floor(q * d + 0.5)), ast_MakeInt(d)), ast_MakeSymbol(SYM_PI));
}

/*Fluxion: trig of x and its multiples as a polynomial in t = tan(x/2), roots 2atan(t) + 2piN, plus x = pi where t has no value*/
int solve_solve_trig_tan(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out) {
    pcas_ast_t *c, *xs, *ts, *roots[SOLVE_MAX] = {NULL}, *pi_test, *r;
    Symbol u;
    double av;
    int nr, n = 0, i;

    if(!has_symbol(e, var) || (!has_operator(e, OP_SIN) && !has_operator(e, OP_COS) && !has_operator(e, OP_TAN) && !has_operator(e, OP_SEC) && !has_operator(e, OP_CSC) && !has_operator(e, OP_COT)))
        return SOLVE_UNKNOWN;
    for(u = SYM_Z; u > SYM_A && (u == var || has_symbol(e, u)); u--)
        ;
    c = ast_Copy(e);
    xs = ast_MakeSymbol(var);
    ts = ast_MakeSymbol(u);
    if(c == NULL || xs == NULL || ts == NULL) {
        ast_Cleanup(c);
        ast_Cleanup(xs);
        ast_Cleanup(ts);
        return SOLVE_UNKNOWN;
    }
    open_multiples(c, xs);
    if(!half_tangent(c, xs, ts, xs) || has_symbol(c, var)) {
        ast_Cleanup(c);
        ast_Cleanup(xs);
        ast_Cleanup(ts);
        return SOLVE_UNKNOWN;
    }
    simplify(c, SIMP_SOLVE);
    solve_clear_denominators(&c);
    nr = pcas_cancelled ? SOLVE_UNKNOWN : solve_ex(c, u, roots, false);
    ast_Cleanup(c);
    for(i = 0; i < nr && n >= 0 && n < SOLVE_MAX; i++) {
        simplify(roots[i], SIMP_ALL); /*-3/3^(1/2) is -sqrt(3) before the atan*/
        r = NULL;
        if(approx_double(roots[i], &av))
            r = atan_pi_multiple(av); /*2atan(-3/3^(1/2)) is -2pi/3, the table doesn't see it through the 3^(1/2)*/
        if(r == NULL)
            r = ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeUnary(OP_TAN_INV, ast_Copy(roots[i])));
        r = r != NULL ? ast_MakeBinary(OP_ADD, r, turns_of(2)) : NULL;
        if(r == NULL) {
            n = SOLVE_UNKNOWN;
            break;
        }
        simplify(r, SIMP_ALL & ~(SIMP_ID_TRIG | SIMP_ID_HYPERBOLIC));
        out[n++] = r;
    }
    for(i = 0; i < nr; i++)
        ast_Cleanup(roots[i]);
    if(n >= 0 && n < SOLVE_MAX && !pcas_cancelled) { /*x = pi, where t has no value*/
        pi_test = ast_MakeSymbol(SYM_PI);
        if(pi_test != NULL && solve_checks_out(expr, var, pi_test, true) == 1)
            out[n++] = ast_MakeBinary(OP_ADD, pi_test, turns_of(2));
        else
            ast_Cleanup(pi_test);
    }
    for(i = 0; i < n && n > 0; i++) { /*each one checked at N = 0*/
        pcas_ast_t *z = ast_Copy(out[i]);

        if(z != NULL) {
            pcas_ast_t *nn = ast_MakeSymbol(SYM_N), *zero = ast_MakeInt(0);

            substitute(z, nn, zero);
            ast_Cleanup(nn);
            ast_Cleanup(zero);
            if(solve_checks_out(expr, var, z, false) == 0) { /*not a root*/
                ast_Cleanup(out[i]);
                out[i] = NULL;
            }
            ast_Cleanup(z);
        }
    }
    if(n > 0) { /*the checked-out ones to the front*/
        int k = 0;

        for(i = 0; i < n; i++)
            if(out[i] != NULL)
                out[k++] = out[i];
        for(i = k; i < n; i++)
            out[i] = NULL;
        n = k;
    }
    ast_Cleanup(xs);
    ast_Cleanup(ts);
    return n == 0 ? SOLVE_UNKNOWN : n;
}

#define HALVE_MAX 8 /*sin(8x)=cos(x) takes 0.35 s, sin(12x) 7.7 s to give up*/

/*Fluxion: sin(2h) is 2 sin(h) cos(h), cos(2h) is 2 cos(h)^2 - 1, when the angle with var has an even number in front. true if changed*/
static bool halve_angles(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *g, *h, *c, *s, *k;
    mp_small v;
    bool changed = false;

    if(e->type != NODE_OPERATOR)
        return false;
    if((isoptype(e, OP_SIN) || isoptype(e, OP_COS)) && has_symbol(e, var)) {
        g = ast_ChildGet(e, 0);
        if(isoptype(g, OP_MULT) && whole_number(ast_ChildGet(g, 0), &v) && v >= 2 && v <= HALVE_MAX && v % 2 == 0) {
            h = ast_Copy(g);
            replace_node(ast_ChildGet(h, 0), ast_MakeInt(v / 2));
            simplify(h, SIMP_SOLVE);
            c = ast_MakeUnary(OP_COS, ast_Copy(h));
            if(isoptype(e, OP_SIN)) {
                s = ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIN, h), c));
            } else {
                ast_Cleanup(h);
                s = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeBinary(OP_POW, c, ast_MakeInt(2))), ast_MakeInt(-1));
            }
            replace_node(e, s);
            return true;
        }
    }
    for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
        changed = halve_angles(k, var) || changed;
    return changed;
}

/*Fluxion: k sin(u) cos(u) with k free of var, k out in *k and u in *u (pointers into t). 2sin(x)cos(x) is sin(2x)*/
static bool sin_cos_term(pcas_ast_t *t, Symbol var, pcas_ast_t **u, pcas_ast_t **k) {
    pcas_ast_t *c, *sin_t = NULL, *cos_t = NULL;

    if(!isoptype(t, OP_MULT))
        return false;
    *k = ast_MakeInt(1);
    for(c = ast_ChildGet(t, 0); c != NULL; c = c->next) {
        if(!has_symbol(c, var))
            *k = ast_MakeBinary(OP_MULT, *k, ast_Copy(c));
        else if(isoptype(c, OP_SIN) && sin_t == NULL)
            sin_t = c;
        else if(isoptype(c, OP_COS) && cos_t == NULL)
            cos_t = c;
        else
            break;
    }
    if(c == NULL && sin_t != NULL && cos_t != NULL && ast_Compare(ast_ChildGet(sin_t, 0), ast_ChildGet(cos_t, 0))) {
        *u = ast_ChildGet(sin_t, 0);
        return true;
    }
    ast_Cleanup(*k);
    *k = NULL;
    return false;
}

/*Fluxion: k sin(u) cos(u) + c = 0 is (k/2) sin(2u) + c = 0, c free of var*/
int solve_solve_sin_cos(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *t, *u = NULL, *k = NULL, *eq, *rest;
    int n;

    if(!isoptype(e, OP_ADD))
        return SOLVE_UNKNOWN;
    for(t = ast_ChildGet(e, 0); t != NULL && k == NULL; t = t->next)
        if(sin_cos_term(t, var, &u, &k))
            break;
    if(t == NULL)
        return SOLVE_UNKNOWN;
    eq = ast_MakeOperator(OP_ADD);
    ast_ChildAppend(eq, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, k, ast_MakeInt(2)), ast_MakeUnary(OP_SIN, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(u)))));
    for(rest = ast_ChildGet(e, 0); rest != NULL; rest = rest->next) {
        if(rest == t)
            continue;
        if(has_symbol(rest, var)) { /*another term with var, not one sine*/
            ast_Cleanup(eq);
            return SOLVE_UNKNOWN;
        }
        ast_ChildAppend(eq, ast_Copy(rest));
    }
    n = solve_ex(eq, var, out, complex);
    ast_Cleanup(eq);
    return n;
}

/*Fluxion: sin(2x) = sin(x) goes through the double angle first, then a product or a quadratic in sin x, cos x*/
int solve_solve_double_angle(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *f = ast_Copy(e);
    int n = SOLVE_UNKNOWN;

    if(f != NULL && halve_angles(f, var) && !pcas_cancelled)
        n = solve_ex(f, var, out, complex);
    ast_Cleanup(f);
    if(n < 0)
        solve_clear_roots(out);
    return n;
}

/*Fluxion: a sin(u) + b cos(u) = 0 with numbers for a and b is tan(u) = -b/a, so sin(x) = cos(x) is tan(x) = 1*/
int solve_solve_trig_ratio(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *t, *f, *sin_t = NULL, *cos_t = NULL, *a = NULL, *b = NULL, *eq;
    int n;

    if(!isoptype(e, OP_ADD) || ast_ChildLength(e) != 2)
        return SOLVE_UNKNOWN;
    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next) {
        pcas_ast_t *solve_coef = NULL, *fn = t;

        if(isoptype(t, OP_MULT) && ast_ChildLength(t) == 2 && !has_symbol(ast_ChildGet(t, 0), var)) { /*a number in either shape*/
            solve_coef = ast_ChildGet(t, 0);
            fn = ast_ChildGet(t, 1);
        }
        if(isoptype(fn, OP_SIN) && sin_t == NULL) {
            sin_t = fn;
            a = solve_coef;
        } else if(isoptype(fn, OP_COS) && cos_t == NULL) {
            cos_t = fn;
            b = solve_coef;
        } else {
            return SOLVE_UNKNOWN;
        }
    }
    if(sin_t == NULL || cos_t == NULL || !ast_Compare(ast_ChildGet(sin_t, 0), ast_ChildGet(cos_t, 0)) || !has_symbol(sin_t, var))
        return SOLVE_UNKNOWN;
    /*tan(u) + b/a. a missing number is 1*/
    f = ast_MakeBinary(OP_DIV, b != NULL ? ast_Copy(b) : ast_MakeInt(1), a != NULL ? ast_Copy(a) : ast_MakeInt(1));
    eq = ast_MakeBinary(OP_ADD, ast_MakeUnary(OP_TAN, ast_Copy(ast_ChildGet(sin_t, 0))), f);
    n = solve_ex(eq, var, out, complex);
    ast_Cleanup(eq);
    return n;
}
