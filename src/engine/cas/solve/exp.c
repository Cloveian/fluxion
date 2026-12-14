#include "shared.h"

/*c b^f read off t, c without the var and b a number or e. *pw is inside t, *coef new. 3^(x-1) or 5 2^x or 2^x/3*/
static bool exp_term(pcas_ast_t *t, Symbol var, pcas_ast_t **solve_coef, pcas_ast_t **pw) {
    pcas_ast_t *c, *inner, *den;

    *solve_coef = *pw = NULL;
    if(isoptype(t, OP_DIV) && !has_symbol(ast_ChildGet(t, 1), var) && exp_term(ast_ChildGet(t, 0), var, &inner, pw)) {
        den = ast_Copy(ast_ChildGet(t, 1));
        *solve_coef = ast_MakeBinary(OP_DIV, inner, den);
        return *solve_coef != NULL;
    }
    if(isoptype(t, OP_POW)) {
        *pw = t;
        *solve_coef = ast_MakeInt(1);
    } else if(isoptype(t, OP_MULT)) {
        *solve_coef = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(t, 0); c != NULL && *solve_coef != NULL; c = c->next) {
            if(!has_symbol(c, var))
                ast_ChildAppend(*solve_coef, ast_Copy(c));
            else if(isoptype(c, OP_POW) && *pw == NULL)
                *pw = c;
            else {
                ast_Cleanup(*solve_coef); /*two powers, or a var in some other shape*/
                *solve_coef = *pw = NULL;
            }
        }
    }
    if(*pw != NULL && *solve_coef != NULL && !has_symbol(ast_ChildGet(*pw, 0), var) && has_symbol(ast_ChildGet(*pw, 1), var)
       && (ast_ChildGet(*pw, 0)->type == NODE_NUMBER || (ast_ChildGet(*pw, 0)->type == NODE_SYMBOL && ast_ChildGet(*pw, 0)->op.symbol == SYM_EULER)))
        return true;
    ast_Cleanup(*solve_coef);
    *solve_coef = *pw = NULL;
    return false;
}

/*Fluxion: c1 a^f + c2 b^g = 0 with *dih*ferent number bases, 2^x = 3^(x-1). logs of both sides, f ln(a) - g ln(b) = ln(-c2/c1), and that one is linear*/
int solve_solve_exp_bases(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *c1, *c2, *p1, *p2, *k, *eq;
    double kv;
    int n;

    if(!isoptype(e, OP_ADD) || ast_ChildLength(e) != 2 || !exp_term(ast_ChildGet(e, 0), var, &c1, &p1))
        return SOLVE_UNKNOWN;
    if(!exp_term(ast_ChildGet(e, 1), var, &c2, &p2)) {
        ast_Cleanup(c1);
        return SOLVE_UNKNOWN;
    }
    k = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, c2, c1)); /*takes both*/
    if(k == NULL || ast_Compare(ast_ChildGet(p1, 0), ast_ChildGet(p2, 0))) { /*the same base is isolate's, or atom's*/
        ast_Cleanup(k);
        return SOLVE_UNKNOWN;
    }
    simplify(k, SIMP_ALL);
    if(!approx_double(k, &kv) || kv <= 0) {
        ast_Cleanup(k);
        return SOLVE_UNKNOWN;
    }
    eq = ast_MakeBinary(OP_ADD,
            ast_MakeBinary(OP_ADD,
                ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(p1, 1)), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(ast_ChildGet(p1, 0)))),
                ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(p2, 1)), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(ast_ChildGet(p2, 0)))))),
            ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), k)));
    if(eq == NULL)
        return SOLVE_UNKNOWN;
    simplify(eq, SIMP_ALL);
    n = solve_ex(eq, var, out, complex);
    ast_Cleanup(eq);
    return solve_keep_checked(expr, var, out, n, false);
}

/*base as p^k with p the smallest whole number that does it (8 is 2^3), itself with k 1 otherwise. a copy*/
static pcas_ast_t *log_root(pcas_ast_t *b, int *k) {
    mp_small v;
    long r, t;
    int i, j;

    *k = 1;
    if(b->type != NODE_NUMBER || !mp_rat_is_integer(b->op.num) || mp_int_to_int(mp_rat_numer_ref(b->op.num), &v) != MP_OK || v < 4 || v > 1000000)
        return ast_Copy(b);
    for(i = 20; i >= 2; i--) {
        r = (long)floor(pow((double)v, 1.0 / i) + 0.5);
        for(t = 1, j = 0; j < i && t <= v; j++)
            t *= r;
        if(r >= 2 && t == v) {
            *k = i;
            return ast_MakeInt((int)r);
        }
    }
    return ast_Copy(b);
}

/*Fluxion: ln(u) + ln(w) + rest = 0 with var in more than one log, ln(x) + ln(x + 2) = 3, or log(x) + log(x - 3) = 1. the logs go into one, u^a w^b = b^(-rest),
that gets solved and the roots that put any argument at 0 or under go (the one log case is isolate's)*/
int solve_solve_logs(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *t, *prod = ast_MakeOperator(OP_MULT), *rest = ast_MakeOperator(OP_ADD), *eq, *base = NULL, *root;
    int logs = 0, n, k;

    if(prod == NULL || rest == NULL || !isoptype(e, OP_ADD)) {
        ast_Cleanup(prod);
        ast_Cleanup(rest);
        return SOLVE_UNKNOWN;
    }
    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next) {
        pcas_ast_t *lg = isoptype(t, OP_LOG) ? t : NULL, *solve_coef = NULL;

        if(isoptype(t, OP_MULT) && ast_ChildGet(t, 2) == NULL && isoptype(ast_ChildGet(t, 1), OP_LOG)) {
            lg = ast_ChildGet(t, 1);
            solve_coef = ast_ChildGet(t, 0);
        }
        if(!has_symbol(t, var)) {
            ast_ChildAppend(rest, ast_Copy(t));
        } else if(lg != NULL && ((ast_ChildGet(lg, 0)->type == NODE_SYMBOL && ast_ChildGet(lg, 0)->op.symbol == SYM_EULER) || ast_ChildGet(lg, 0)->type == NODE_NUMBER)
                  && (solve_coef == NULL || solve_coef->type == NODE_NUMBER) && has_symbol(lg, var)) {
            root = log_root(ast_ChildGet(lg, 0), &k); /*log(x) is base 10, all of them need the same root, log(x, 8) is 1/3 of log(x, 2)*/
            if(base != NULL && !ast_Compare(base, root)) {
                ast_Cleanup(root);
                logs = 0;
                break;
            }
            if(base == NULL)
                base = root;
            else
                ast_Cleanup(root);
            ast_ChildAppend(prod, ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(lg, 1)), ast_MakeBinary(OP_DIV, solve_coef == NULL ? ast_MakeInt(1) : ast_Copy(solve_coef), ast_MakeInt(k))));
            logs++;
        } else {
            logs = 0;
            break;
        }
    }
    if(logs < 2) {
        ast_Cleanup(base);
        ast_Cleanup(prod);
        ast_Cleanup(rest);
        return SOLVE_UNKNOWN;
    }
    /*prod - b^(-rest) = 0*/
    eq = ast_MakeBinary(OP_ADD, prod,
            ast_MakeBinary(OP_MULT, ast_MakeInt(-1),
                           ast_MakeBinary(OP_POW, ast_Copy(base), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), rest))));
    ast_Cleanup(base);
    if(eq == NULL)
        return SOLVE_UNKNOWN;
    simplify(eq, SIMP_ALL); /*e^(ln(10)) is 10 before it goes in a root*/
    n = solve_ex(eq, var, out, complex);
    ast_Cleanup(eq);

    return solve_keep_checked(expr, var, out, n, true);
}

/*c log(A, x) + rest = 0 with x only as the base: log_x(A) = d is x = A^(1/d). letters can't be checked after, a base over 0 and not 1 is on the one who types it*/
int solve_log_base(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out) {
    pcas_ast_t *t, *lg = NULL, *coef = NULL, *rest = ast_MakeOperator(OP_ADD), *d, *r;
    bool bad = false;
    int n = SOLVE_UNKNOWN;

    if(rest == NULL || !isoptype(e, OP_ADD)) {
        ast_Cleanup(rest);
        return SOLVE_UNKNOWN;
    }
    for(t = ast_ChildGet(e, 0); t != NULL && !bad; t = t->next) {
        if(!has_symbol(t, var))
            ast_ChildAppend(rest, ast_Copy(t));
        else if(lg != NULL)
            bad = true;
        else if(isoptype(t, OP_LOG))
            lg = t;
        else if(isoptype(t, OP_MULT) && ast_ChildGet(t, 2) == NULL && !has_symbol(ast_ChildGet(t, 0), var) && isoptype(ast_ChildGet(t, 1), OP_LOG)) {
            coef = ast_ChildGet(t, 0);
            lg = ast_ChildGet(t, 1);
        } else
            bad = true;
    }
    if(bad || lg == NULL || ast_ChildGet(lg, 0)->type != NODE_SYMBOL || ast_ChildGet(lg, 0)->op.symbol != var || has_symbol(ast_ChildGet(lg, 1), var)) {
        ast_Cleanup(rest);
        return SOLVE_UNKNOWN;
    }
    d = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), rest), coef != NULL ? ast_Copy(coef) : ast_MakeInt(1)); /*rest is d's now*/
    simplify(d, SIMP_ALL);
    if(d != NULL && !is_ast_int(d, 0)) {
        r = ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(lg, 1)), ast_MakeBinary(OP_DIV, ast_MakeInt(1), d));
        d = NULL;
        simplify(r, SIMP_ALL);
        out[0] = r;
        n = 1;
        if(!has_other_letter(expr, var))
            n = solve_keep_checked(expr, var, out, n, true);
    }
    ast_Cleanup(d);
    return n;
}

/*Fluxion: the first sin / cos / tan, log of var stuff or base^(var stuff) in e*/
pcas_ast_t *solve_atom_of(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c, *a;

    if(e->type != NODE_OPERATOR)
        return NULL;
    if((isoptype(e, OP_SIN) || isoptype(e, OP_COS) || isoptype(e, OP_TAN)) && has_symbol(e, var))
        return e;
    if(isoptype(e, OP_LOG) && !has_symbol(ast_ChildGet(e, 0), var) && has_symbol(e, var)) /*ln(x)^2 - ln(x) - 2*/
        return e;
    if(isoptype(e, OP_POW) && !has_symbol(ast_ChildGet(e, 0), var) && has_symbol(ast_ChildGet(e, 1), var))
        return e;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if((a = solve_atom_of(c, var)) != NULL)
            return a;
    return NULL;
}

/*k when b is a^k for a whole k, else 0. same base is 1, 4 and 2 is 2*/
static mp_small power_of_base(pcas_ast_t *b, pcas_ast_t *a) {
    mp_small bv, av, v, k;

    if(ast_Compare(b, a))
        return 1;
    if(!whole_number(b, &bv) || !whole_number(a, &av) || av < 2 || bv < 2)
        return 0;
    for(k = 1, v = av; v < bv; k++) {
        if(v > bv / av) /*v * av would pass b, or wrap*/
            return 0;
        v *= av;
    }
    return v == bv ? k : 0;
}

/*b^(k E) with E = n x + d, g = b^x: u^n times b^d. false when n isn't a whole number from 1 or d still has the var in it*/
static bool shift_atom(pcas_ast_t *e, pcas_ast_t *g, Symbol var, Symbol u, mp_small k) {
    pcas_ast_t *vs = ast_MakeSymbol(var), *ex = ast_ChildGet(e, 1), *ge = ast_ChildGet(g, 1), *d, *pw;
    double e0, e1, g0, g1, r, nn;
    bool ok = false;

    if(vs == NULL)
        return false;
    if(number_at(ex, vs, 0, &e0) && number_at(ex, vs, 1, &e1) && number_at(ge, vs, 0, &g0) && number_at(ge, vs, 1, &g1) && g1 != g0) {
        r = k * (e1 - e0) / (g1 - g0);
        nn = floor(r + 0.5);
        if(nn >= 1 && fabs(r - nn) < 1e-9) {
            d = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(k), ast_Copy(ex)), ast_MakeBinary(OP_MULT, ast_MakeInt(-(long)nn), ast_Copy(ge)));
            if(d != NULL)
                simplify(d, SIMP_SOLVE);
            if(d != NULL && !has_symbol(d, var)) {
                pw = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_MakeSymbol(u), ast_MakeInt((long)nn)), ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(g, 0)), d));
                d = NULL;
                replace_node(e, pw);
                ok = true;
            }
            ast_Cleanup(d);
        }
    }
    ast_Cleanup(vs);
    return ok;
}

/*Fluxion: every g in e becomes u, e^(2x) is u^2 for g = e^x. false when a power of the base isn't a whole mutliple of g's*/
bool solve_swap_atom(pcas_ast_t *e, pcas_ast_t *g, Symbol var, Symbol u) {
    pcas_ast_t *c, *q;
    mp_small k;

    if(ast_Compare(e, g)) {
        replace_node(e, ast_MakeSymbol(u));
        return true;
    }
    if(e->type != NODE_OPERATOR)
        return true;
    if(isoptype(g, OP_POW) && isoptype(e, OP_POW) && ast_ChildGet(e, 1) != NULL /*oom*/ && (k = power_of_base(ast_ChildGet(e, 0), ast_ChildGet(g, 0))) > 0
       && has_symbol(ast_ChildGet(e, 1), var)) {
        q = ast_MakeBinary(OP_MULT, ast_MakeInt(k), ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(e, 1)), ast_Copy(ast_ChildGet(g, 1))));
        if(q == NULL)
            return false;
        simplify(q, SIMP_SOLVE);
        fold_number_divs(q);
        if(q->type != NODE_NUMBER || !mp_rat_is_integer(q->op.num)) {
            ast_Cleanup(q);
            return shift_atom(e, g, var, u, k); /*3^(x+1) is 3 u, 2^(2x+1) is 2 u^2*/
        }
        replace_node(e, ast_MakeBinary(OP_POW, ast_MakeSymbol(u), q));
        return true;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!solve_swap_atom(c, g, var, u))
            return false;
    return true;
}

/*power in e with var in the exponent and the smallest whole base, cur if none beats it. 4^x and 2^x pick 2^x*/
pcas_ast_t *solve_smaller_base(pcas_ast_t *e, Symbol var, pcas_ast_t *cur) {
    pcas_ast_t *c;
    mp_small bv, cv;

    if(e->type != NODE_OPERATOR)
        return cur;
    if(isoptype(e, OP_POW) && has_symbol(ast_ChildGet(e, 1), var) && !has_symbol(ast_ChildGet(e, 0), var)
       && whole_number(ast_ChildGet(e, 0), &bv) && whole_number(ast_ChildGet(cur, 0), &cv) && bv < cv)
        cur = e;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        cur = solve_smaller_base(c, var, cur);
    return cur;
}
