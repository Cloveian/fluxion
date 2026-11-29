/*Fluxion: steps for tangent(, critical(, extrema(, inflect( and implicit(, built from the *dih*rivative and equation steps. not in upstream PineappleCAS.*/

#include "steps.h"

/*d/dvar of f (at the point at, or at var itself) as *dih*rivative steps, new lines on the end of out. the last line is the slope, as a tree: new. NULL when a rule doesn't fit*/
static pcas_ast_t *derive_lines(steps_t *out, pcas_ast_t *f, pcas_ast_t *at, Symbol var) {
    static steps_t t;
    pcas_ast_t *d = ast_MakeOperator(OP_DERIV), *slope;
    int i, start = out->n;
    bool first = out->n == 0;

    if(d == NULL)
        return NULL;
    ast_ChildAppend(d, ast_Copy(f));
    ast_ChildAppend(d, ast_MakeSymbol(var));
    ast_ChildAppend(d, at != NULL ? ast_Copy(at) : ast_MakeSymbol(var));
    if(!steps_derivative(d, first ? out : &t)) {
        ast_Cleanup(d);
        return NULL;
    }
    ast_Cleanup(d);
    if(!first) {
        if(out->n + t.n > STEPS_MAX) {
            steps_free(&t);
            return NULL;
        }
        for(i = 0; i < t.n; i++) {
            out->line[out->n] = t.line[i];
            out->line[out->n++].level += (unsigned char)out->depth;
        }
        t.n = 0;
    }
    for(i = start + 1; i < out->n - 1; i++) /*the rule by rule lines between the d/dx and its answer are working*/
        out->line[i].level++;
    slope = ast_Copy(out->line[out->n - 1].eq[0].left);
    return slope;
}

/*left = right as a line, shown the way it was built*/
static step_t *put_eq(steps_t *s, pcas_ast_t *left, pcas_ast_t *right) {
    step_t *l = steps_eq(s, left, right);

    if(l != NULL)
        l->as_is = true;
    return l;
}

/*e = 0 and its solving steps after it, or just var = the roots when there are no steps for it. false if solve can't*/
static bool zeros_lines(steps_t *out, pcas_ast_t *e, Symbol var) {
    static steps_t t;
    pcas_ast_t *zero = ast_MakeInt(0), *roots[SOLVE_MAX] = {NULL};
    step_t *l;
    int n, i;
    bool ok = false;

    if(zero == NULL)
        return false;
    steps_rule(&out->line[out->n - 1], "set it to 0");
    l = steps_eq(out, ast_Copy(e), ast_Copy(zero));
    if(l == NULL)
        goto done;
    if(steps_solve(e, zero, var, METHOD_OPTIMAL, &t) && steps_append(out, &t)) {
        ok = true;
        goto done;
    }
    n = solve_ex(e, var, roots, false);
    if(n < 1 || n > STEP_EQS_MAX)
        goto done;
    steps_rule(l, "solve");
    l = steps_eq(out, ast_MakeSymbol(var), roots[0]);
    for(i = 1; l != NULL && i < n; i++) {
        l->eq[i].left = ast_MakeSymbol(var);
        l->eq[i].right = roots[i];
        l->eqs = i + 1;
    }
    for(i = 0; i < n; i++) /*taken by the line, or freed below when there was none*/
        roots[i] = l == NULL ? roots[i] : NULL;
    ok = l != NULL;
done:
    for(i = 0; i < SOLVE_MAX; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(zero);
    return ok;
}

/*e with x = a, bare x too*/
static pcas_ast_t *plug_in(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t *a) {
    pcas_ast_t *c = ast_Copy(e);

    if(c != NULL && c->type == NODE_SYMBOL && c->op.symbol == x->op.symbol) {
        ast_Cleanup(c);
        return ast_Copy(a);
    }
    substitute(c, x, a);
    return c;
}

pcas_ast_t *taylor_term(pcas_ast_t *c, pcas_ast_t *a, Symbol var, int k) {
    pcas_ast_t *x = ast_MakeSymbol(var), *base;

    if(k == 0) {
        ast_Cleanup(x);
        return c;
    }
    base = is_ast_int(a, 0) ? x : ast_MakeBinary(OP_ADD, x, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a)));
    c = ast_MakeBinary(OP_MULT, c, k == 1 ? base : ast_MakeBinary(OP_POW, base, ast_MakeInt(k)));
    simplify(c, SIMP_ALL);
    return c;
}

/*f(a) + f'(a)(x-a) + ... to order n (0 to 8): f(a), then each *dih*rivative with its steps and its value over k!, then the sum. false when it doesn't fit the page*/
static bool taylor_lines(steps_t *out, pcas_ast_t *f, pcas_ast_t *a, int n, Symbol var) {
    static const char *const plug[] = { "f at the point", "plug in", "plug in, over 2", "plug in, over 6", "plug in, over 24", "plug in, over 120",
                                        "plug in, over 720", "plug in, over 5040", "plug in, over 40320" };
    pcas_ast_t *d = ast_Copy(f), *x = ast_MakeSymbol(var), *sum = ast_MakeOperator(OP_ADD), *c, *next;
    bool ok = d != NULL && x != NULL && sum != NULL && n >= 0 && n <= 8;
    int k, fact = 1;

    for(k = 0; ok && k <= n && !pcas_cancelled; k++) {
        if(k > 0) {
            steps_rule(&out->line[out->n - 1], "the next derivative");
            next = derive_lines(out, d, NULL, var);
            ast_Cleanup(d);
            d = next;
            if(d == NULL)
                break;
            fact *= k;
            steps_rule(&out->line[out->n - 1], plug[k]);
        }
        c = plug_in(d, x, a);
        if(k == 0) {
            ok = steps_expr(out, c) != NULL;
            steps_rule(&out->line[out->n - 1], plug[0]);
            c = plug_in(d, x, a);
        }
        c = ast_MakeBinary(OP_DIV, c, ast_MakeInt(fact));
        simplify(c, SIMP_ALL);
        ok = ok && steps_expr(out, ast_Copy(c)) != NULL;
        if(is_ast_int(c, 0))
            ast_Cleanup(c);
        else
            ast_ChildAppend(sum, taylor_term(c, a, var, k));
    }
    ok = ok && d != NULL && !pcas_cancelled;
    if(ok) {
        steps_rule(&out->line[out->n - 1], "add the terms up");
        if(ast_ChildLength(sum) == 0)
            ok = steps_expr(out, ast_MakeInt(0)) != NULL;
        else
            simplify(sum, SIMP_NORMALIZE | SIMP_COMMUTATIVE);
        if(ok && ast_ChildLength(sum) > 0) {
            ok = steps_expr(out, sum) != NULL;
            sum = NULL;
        }
    }
    ast_Cleanup(d);
    ast_Cleanup(x);
    ast_Cleanup(sum);
    return ok;
}

/*y = m(x - a) + y0, worked out into y = mx + b. normal: m is -1/slope, or x = a where the slope is 0*/
static bool tangent_lines(steps_t *out, pcas_ast_t *f, pcas_ast_t *a, Symbol var, bool normal) {
    pcas_ast_t *m, *y0, *x = ast_MakeSymbol(var), *y, *line, *sub;
    Symbol ys = var == SYM_Y ? SYM_Z : SYM_Y;

    if((m = derive_lines(out, f, a, var)) == NULL) {
        ast_Cleanup(x);
        return false;
    }
    if(normal) {
        if(is_ast_int(m, 0)) {
            steps_rule(&out->line[out->n - 1], "flat there, so the normal is straight up");
            ast_Cleanup(m);
            return steps_eq(out, x, ast_Copy(a)) != NULL && !pcas_cancelled;
        }
        steps_rule(&out->line[out->n - 1], "the normal's slope is -1 over that");
        line = ast_MakeBinary(OP_DIV, ast_MakeInt(-1), m);
        simplify(line, SIMP_ALL);
        m = ast_Copy(line);
        if(steps_expr(out, line) == NULL) {
            ast_Cleanup(m);
            ast_Cleanup(x);
            return false;
        }
    }
    /*the point, y at x = a*/
    steps_rule(&out->line[out->n - 1], "the point");
    sub = plug_in(f, x, a);
    y0 = ast_Copy(sub);
    simplify(y0, SIMP_ALL);
    if(steps_expr(out, sub) == NULL || steps_expr(out, ast_Copy(y0)) == NULL) {
        ast_Cleanup(m);
        ast_Cleanup(y0);
        ast_Cleanup(x);
        return false;
    }
    /*y - y0 = m(x - a)*/
    steps_rule(&out->line[out->n - 1], "point-slope form");
    y = ast_MakeSymbol(ys);
    put_eq(out, ast_MakeBinary(OP_ADD, ast_Copy(y), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(y0))),
           ast_MakeBinary(OP_MULT, ast_Copy(m), ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a)))));
    steps_rule(&out->line[out->n - 1], "solve for y");
    line = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(m), ast_Copy(x)),
                          ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_Copy(m), ast_Copy(a))), ast_Copy(y0)));
    simplify(line, SIMP_ALL);
    steps_eq(out, y, line);
    ast_Cleanup(m);
    ast_Cleanup(y0);
    ast_Cleanup(x);
    return !pcas_cancelled;
}

/*f'' at each of the zeros of f', the number against 0: under is a max, over a min. false when there are none to show or one isn't a number*/
static bool sign_lines(steps_t *out, pcas_ast_t *d1, pcas_ast_t *d2, Symbol var) {
    pcas_ast_t *roots[SOLVE_MAX] = {NULL}, *x = ast_MakeSymbol(var), *v;
    step_t *l = NULL;
    int n = solve_ex(d1, var, roots, false), i;
    double dv;
    bool ok = n >= 1 && n <= STEP_EQS_MAX;

    steps_rule(&out->line[out->n - 1], "f'' there, under 0 is a max and over 0 a min");
    for(i = 0; ok && i < n; i++) {
        v = ast_Copy(d2);
        substitute(v, x, roots[i]);
        simplify(v, SIMP_ALL);
        ok = approx_double(v, &dv);
        if(!ok) {
            ast_Cleanup(v);
            break;
        }
        if(i == 0) {
            l = steps_eq(out, v, ast_MakeInt(0));
            ok = l != NULL;
        } else {
            l->eq[i].left = v;
            l->eq[i].right = ast_MakeInt(0);
            l->eqs = i + 1;
        }
        if(ok)
            l->eq[i].rel = dv < 0 ? '<' : '>';
    }
    for(i = 0; i < SOLVE_MAX; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(x);
    return ok;
}

/*f' over 0 (going up) and f' under 0 (going down), each with its inequality steps*/
static bool slopes_lines(steps_t *out, pcas_ast_t *f, Symbol var) {
    static steps_t t;
    static const char *const say[] = { "it goes up where f' is over 0", "and down where f' is under 0" };
    pcas_ast_t *d1 = derive_lines(out, f, NULL, var), *zero = ast_MakeInt(0);
    const char rel[] = { '>', '<' };
    step_t *l;
    int i;
    bool ok = d1 != NULL && zero != NULL && has_symbol(d1, var);

    for(i = 0; ok && i < 2; i++) {
        steps_rule(&out->line[out->n - 1], say[i]);
        l = steps_eq(out, ast_Copy(d1), ast_Copy(zero));
        ok = l != NULL;
        if(ok) {
            l->eq[0].rel = rel[i];
            ok = steps_ineq(d1, zero, rel[i], var, &t) && steps_append(out, &t);
        }
    }
    ast_Cleanup(d1);
    ast_Cleanup(zero);
    return ok;
}

/*dy/dx = -(dF/dx)/(dF/dy): both partials with their steps (the other letter stays put), then the quotient*/
static bool implicit_lines(steps_t *out, pcas_ast_t *f, Symbol y, Symbol x) {
    pcas_ast_t *fx = derive_lines(out, f, NULL, x), *fy = NULL, *ans;

    if(fx != NULL) {
        steps_rule(&out->line[out->n - 1], "now with respect to y");
        fy = derive_lines(out, f, NULL, y);
    }
    if(fx == NULL || fy == NULL || is_ast_int(fy, 0)) {
        ast_Cleanup(fx);
        ast_Cleanup(fy);
        return false;
    }
    steps_rule(&out->line[out->n - 1], "dy/dx = -(dF/dx)/(dF/dy)");
    ans = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), fx), fy);
    simplify(ans, SIMP_ALL);
    return steps_expr(out, ans) != NULL;
}

bool steps_command(int kind, pcas_ast_t *f, pcas_ast_t *a, int n, Symbol var, steps_t *out) {
    pcas_ast_t *d1, *d2 = NULL;
    bool ok = false;

    out->n = 0;
    if(kind == STEPS_INCREASING) {
        ok = slopes_lines(out, f, var);
    } else if(kind == STEPS_TAYLOR) {
        ok = a != NULL && taylor_lines(out, f, a, n, var);
    } else if(kind == STEPS_IMPLICIT) {
        ok = a != NULL && a->type == NODE_SYMBOL && implicit_lines(out, f, a->op.symbol, var);
    } else if(kind == STEPS_TANGENT || kind == STEPS_NORMAL) {
        ok = tangent_lines(out, f, a, var, kind == STEPS_NORMAL);
    } else if((d1 = derive_lines(out, f, NULL, var)) != NULL) {
        if(kind == STEPS_CRITICAL) {
            ok = zeros_lines(out, d1, var);
        } else if(kind == STEPS_INFLECT) {
            steps_rule(&out->line[out->n - 1], "the slope of that");
            d2 = derive_lines(out, d1, NULL, var);
            ok = d2 != NULL && zeros_lines(out, d2, var);
        } else if(zeros_lines(out, d1, var)) {
            steps_rule(&out->line[out->n - 1], "the slope of the slope");
            d2 = derive_lines(out, d1, NULL, var);
            ok = d2 != NULL && sign_lines(out, d1, d2, var);
        }
        ast_Cleanup(d1);
        ast_Cleanup(d2);
    }
    if(!ok || pcas_cancelled) {
        steps_free(out);
        return false;
    }
    steps_shown(out);
    return true;
}
