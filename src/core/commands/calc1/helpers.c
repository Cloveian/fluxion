#include "core/commands/calc1/calc1_cmds.h"
#include "core/commands/calc1.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/commands/ineq.h"
#include "core/work.h"
#include "engine/cas/steps.h"

#include <math.h>
#include <string.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

pcas_ast_t *derive(pcas_ast_t *f, Symbol var, int times) {
    pcas_ast_t *e = ast_Copy(f), *x = ast_MakeSymbol((Symbol)var), *d;

    for(; times > 0 && e != NULL; times--) {
        d = slope_of(e, x);
        ast_Cleanup(e);
        e = d;
    }
    ast_Cleanup(x);
    return e;
}

/* f with v put in for var, worked out */
pcas_ast_t *value_at(pcas_ast_t *f, Symbol var, pcas_ast_t *v) {
    pcas_ast_t *e = ast_Copy(f), *x = ast_MakeSymbol((Symbol)var);

    if(e == NULL) { /* oom */
        ast_Cleanup(x);
        return NULL;
    }
    if(e->type == NODE_SYMBOL && e->op.symbol == var) {
        ast_Cleanup(e);
        e = ast_Copy(v);
    } else {
        substitute(e, x, v);
    }
    ast_Cleanup(x);
    simplify(e, SIMP_ALL);
    return e;
}

/* var -> a from one side (-1 or 1, 0 for both), worked out */
pcas_ast_t *limit_at(pcas_ast_t *f, Symbol var, pcas_ast_t *a, int side) {
    pcas_ast_t *e = ast_MakeOperator(OP_LIMIT);

    ast_ChildAppend(e, ast_Copy(f));
    ast_ChildAppend(e, ast_MakeSymbol((Symbol)var));
    ast_ChildAppend(e, ast_Copy(a));
    if(side != 0)
        ast_ChildAppend(e, ast_MakeInt(side));
    simplify(e, SIMP_ALL);
    return e;
}

/* r a thousandth to one side (side is -1 or 1), not worked out */
pcas_ast_t *beside(pcas_ast_t *r, int side) {
    return ast_MakeBinary(OP_ADD, ast_Copy(r), ast_MakeBinary(OP_DIV, ast_MakeInt(side), ast_MakeInt(1000)));
}

bool numbers_same(double a, double b) {
    return fabs(a - b) <= 1e-9 * (fabs(b) > 1 ? fabs(b) : 1);
}

bool value_finite(pcas_ast_t *e) {
    return e != NULL && !has_symbol(e, SYM_INF) && !has_symbol(e, SYM_DNE);
}

bool values_same(pcas_ast_t *p, pcas_ast_t *q) {
    pcas_ast_t *d;
    double a, b;
    bool same;

    if(approx_double(p, &a) && approx_double(q, &b))
        return numbers_same(a, b);
    d = ast_MakeBinary(OP_ADD, ast_Copy(p), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(q)));
    simplify(d, SIMP_ALL);
    same = d != NULL && is_ast_int(d, 0); /*NULL is oom*/
    ast_Cleanup(d);
    return same;
}

/* the limit from each side and f(a), each NULL when there isn't one, with the verdict under them */
ans_t *limits_ans(pcas_ast_t *left, pcas_ast_t *right, pcas_ast_t *at, const char *verdict) {
    ans_t *col = ans_col(0);

    ans_add(col, labelled_ans("from the left", left != NULL ? value_ans(left) : ans_text("undefined", 0)));
    ans_add(col, labelled_ans("from the right", right != NULL ? value_ans(right) : ans_text("undefined", 0)));
    ans_add(col, at != NULL ? labelled_ans("f(a)", value_ans(at)) : ans_text("f(a) is undefined", 0));
    ans_add(col, ans_text(verdict, 0));
    return col;
}

/* the roots of f = 0 and how many, a message when there's no list of them */
int calc1_zeros_of(pcas_ast_t *f, Symbol var, pcas_ast_t **roots, const char **message) {
    int n = solve_ex(f, var, roots, false);

    if(n == SOLVE_ALL)
        *message = "always 0";
    else if(n < 0)
        *message = "f'=0: no solution";
    return n;
}

/* e with N = n as a number, false when it isn't one */
static bool family_at(pcas_ast_t *e, int n, double *v) {
    pcas_ast_t *c = ast_Copy(e), *nv = ast_MakeSymbol(SYM_N), *to = ast_MakeInt(n);
    bool ok = false;

    if(c != NULL && nv != NULL && to != NULL) {
        substitute(c, nv, to);
        ok = approx_double(c, v);
    }
    ast_Cleanup(c);
    ast_Cleanup(nv);
    ast_Cleanup(to);
    return ok;
}

/* q at N = 0, 1, 2 is each some p at N -16..16, so q is already inside p (N pi/2 in N pi/4) */
static bool same_family(pcas_ast_t *p, pcas_ast_t *q) {
    double a, b;
    int n, m;
    bool found;

    for(n = 0; n < 3; n++) {
        if(!family_at(q, n, &b))
            return false;
        for(m = -16, found = false; m <= 16 && !found; m++)
            found = family_at(p, m, &a) && fabs(a - b) <= 1e-6 * (1 + fabs(a));
        if(!found)
            return false;
    }
    return true;
}

/* holes of d (a *dih*rivative of f) that f is defined at, |x| and x^(2/3) at 0, put in roots in order. new count back */
int calc1_add_holes(pcas_ast_t *f, pcas_ast_t *d, Symbol var, pcas_ast_t **roots, int k) {
    domain_t dom;
    pcas_ast_t *x = ast_MakeSymbol(var);
    double h, r;
    int i, j, p;
    bool seen;

    if(x == NULL || !domain(d, var, &dom)) {
        ast_Cleanup(x);
        return k;
    }
    for(i = 0; i < dom.nholes && k < SOLVE_MAX; i++) {
        if(has_symbol(dom.holes[i], SYM_N)) { /* a family, |sin(x)| at N pi. f has to be defined at its N = 0 member */
            pcas_ast_t *zero = ast_MakeInt(0), *at = ast_Copy(dom.holes[i]), *nv = ast_MakeSymbol(SYM_N);

            seen = at == NULL || zero == NULL || nv == NULL;
            if(!seen) {
                substitute(at, nv, zero);
                simplify(at, SIMP_ALL);
                seen = !approx_double(at, &h) || !defined_across(f, x, at, at);
            }
            for(j = 0; j < k && !seen; j++)
                seen = has_symbol(roots[j], SYM_N) && same_family(roots[j], dom.holes[i]);
            if(!seen) {
                for(p = k; p > 0 && family_at(roots[p - 1], 0, &r) && r > h; p--) /* in by where it starts */
                    roots[p] = roots[p - 1];
                roots[p] = ast_Copy(dom.holes[i]);
                k++;
            }
            ast_Cleanup(zero);
            ast_Cleanup(at);
            ast_Cleanup(nv);
            continue;
        }
        if(!approx_double(dom.holes[i], &h))
            continue;
        seen = !defined_across(f, x, dom.holes[i], dom.holes[i]); /* 1/x and x ln(x) have nothing at 0 */
        for(j = 0; j < k && !seen; j++)
            seen = approx_double(roots[j], &r) && fabs(r - h) < 1e-9;
        if(seen)
            continue;
        for(p = k; p > 0 && approx_double(roots[p - 1], &r) && r > h; p--)
            roots[p] = roots[p - 1];
        roots[p] = ast_Copy(dom.holes[i]);
        k++;
    }
    ast_Cleanup(x);
    domain_free(&dom);
    return k;
}

/* f'(a) worked out. NULL on oom, or with a message when f or f' is undefined at a */
pcas_ast_t *slope_at(pcas_ast_t *f, Symbol var, pcas_ast_t *a, const char **message) {
    pcas_ast_t *d = derive(f, var, 1), *m;

    if(d == NULL)
        return NULL;
    if(bottom_zero(f, var, a) || bottom_zero(d, var, a)) { /* simplify says 0/0 is 1, |x| at 0 would get a slope */
        *message = "f or f': undefined";
        ast_Cleanup(d);
        return NULL;
    }
    m = value_at(d, var, a);
    ast_Cleanup(d);
    return m;
}
