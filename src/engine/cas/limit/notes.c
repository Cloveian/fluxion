#include "shared.h"

/*lim of f as var -> a, a line for the steps. new*/
pcas_ast_t *lim(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir) {
    pcas_ast_t *l = ast_MakeOperator(OP_LIMIT);

    if(l == NULL)
        return NULL;
    ast_ChildAppend(l, ast_Copy(f));
    ast_ChildAppend(l, ast_Copy(var));
    ast_ChildAppend(l, ast_Copy(a));
    if(dir != 0)
        ast_ChildAppend(l, ast_MakeInt(dir));
    return l;
}

/*on the way to e, by rule, when there's steps to keep. takes e*/
step_t *limit_step(steps_t *s, step_t *l, const char *rule, pcas_ast_t *e) {
    if(s == NULL) {
        ast_Cleanup(e);
        return NULL;
    }
    if(rule != NULL)
        steps_rule(l, rule);
    return steps_expr(s, e);
}

/*plugged in: e with a in it as written, then v. hands v back*/
pcas_ast_t *limit_plug_in(steps_t *s, step_t *l, pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a, pcas_ast_t *v) {
    pcas_ast_t *raw;

    if(s == NULL)
        return v;
    raw = ast_Copy(e);
    if(raw != NULL)
        substitute(raw, var, a);
    l = limit_step(s, l, "x = a", raw);
    limit_step(s, l, NULL, ast_Copy(v));
    return v;
}

/*root(x^2+x) - x at inf the paper way: times the conjugate over itself, then top and bottom over the bottom's top power. the new line, or l when it isn't that shape*/
step_t *limit_conjugate_steps(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *p, *q, *top, *bottom, *bot_over, *c;
    int m = 0, d;

    if(s == NULL || inf_sign(a) <= 0 || !isoptype(f, OP_ADD) || ast_ChildLength(f) != 2 || !limit_has_root(f))
        return l;
    p = ast_ChildGet(f, 0);
    q = ast_ChildGet(f, 1);
    if(!limit_has_root(p) || (limit_has_root(q) && isoptype(p, OP_MULT) && is_ast_int(ast_ChildGet(p, 0), -1))) { /*the root that isn't negated goes first*/
        p = ast_ChildGet(f, 1);
        q = ast_ChildGet(f, 0);
    }
    top = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(p), ast_MakeInt(2)),
        ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, ast_Copy(q), ast_MakeInt(2))));
    bottom = ast_MakeBinary(OP_ADD, ast_Copy(p), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(q)));
    simplify(top, SIMP_LIGHT);
    expand(top, EXP_ALL);
    simplify(top, SIMP_LIGHT | SIMP_LIKE_TERMS);
    simplify(bottom, SIMP_LIGHT);
    c = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom));
    l = limit_step(s, l, "(a - b)(a + b) = a^2 - b^2", lim(c, var, a, 0));
    ast_Cleanup(c);
    if(isoptype(bottom, OP_ADD)) {
        for(q = ast_ChildGet(bottom, 0); q != NULL && m >= 0; q = q->next) {
            d = limit_term_degree(q, var);
            m = d < 0 ? -1 : d > m ? d : m;
        }
        if(m >= 1 && poly_degree(top, var->op.symbol, NULL) >= 0) {
            bot_over = ast_MakeOperator(OP_ADD);
            for(q = ast_ChildGet(bottom, 0); q != NULL; q = q->next)
                ast_ChildAppend(bot_over, limit_term_over(q, var, m));
            c = ast_MakeBinary(OP_DIV, limit_spread(top, var, m), bot_over);
            l = limit_step(s, l, "f/g = (f/x^n)/(g/x^n)", lim(c, var, a, 0));
            ast_Cleanup(c);
        }
    }
    ast_Cleanup(top);
    ast_Cleanup(bottom);
    return l;
}

/*squeeze page: -|g| <= f <= |g|, then 0 <= lim f <= 0. g is what the sin or cos is times. last gets the final line*/
void limit_squeeze_lines(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, pcas_ast_t *g, bool is_sin, step_t **last) {
    pcas_ast_t *size, *lower;
    step_t *n;

    if(s == NULL)
        return;
    size = ast_MakeUnary(OP_ABS, ast_Copy(g));
    simplify(size, SIMP_ALL);
    lower = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(size));
    simplify(lower, SIMP_ALL);
    steps_rule(l, is_sin ? "-1 <= sin <= 1" : "-1 <= cos <= 1");
    n = steps_eq(s, ast_Copy(f), size);
    if(n == NULL) {
        ast_Cleanup(lower);
        return;
    }
    n->eq[0].low = lower;
    n->eq[0].low_rel = n->eq[0].rel = 'l';
    steps_rule(n, "lim g = lim h");
    n = steps_eq(s, lim(f, var, a, dir), ast_MakeInt(0));
    if(n != NULL) {
        n->eq[0].low = ast_MakeInt(0);
        n->eq[0].low_rel = n->eq[0].rel = 'l';
    }
    *last = n;
}

/*page for a limit that keeps going round: f at the top of its sin(x) or cos(x), then at the bottom. NULL with no sin(x) or cos(x) of the bare letter*/
step_t *limit_round_lines(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var) {
    static const char *const spots[2][2] = { { "x = 0, 2pi, ...", "x = pi, 3pi, ..." }, { "x = pi/2, 5pi/2, ...", "x = 3pi/2, 7pi/2, ..." } };
    pcas_ast_t *found[STEPS_FOUND_MAX], *at[2], *v[2];
    bool sine = steps_find(f, OP_SIN, found, 0) > 0;
    double x[2];
    step_t *n = NULL;
    int i;

    if(s == NULL || (!sine && steps_find(f, OP_COS, found, 0) == 0) || !ast_Compare(ast_ChildGet(found[0], 0), var))
        return NULL;
    at[0] = sine ? ast_MakeBinary(OP_DIV, ast_MakeSymbol(SYM_PI), ast_MakeInt(2)) : ast_MakeInt(0);
    at[1] = sine ? ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(3), ast_MakeSymbol(SYM_PI)), ast_MakeInt(2)) : ast_MakeSymbol(SYM_PI);
    for(i = 0; i < 2; i++) {
        v[i] = ast_Copy(f);
        substitute(v[i], var, at[i]);
        simplify(v[i], SIMP_ALL);
        ast_Cleanup(at[i]);
    }
    if(approx_double(v[0], &x[0]) && approx_double(v[1], &x[1]) && x[0] != x[1]) {
        n = limit_step(s, l, spots[sine][0], v[0]);
        return limit_step(s, n, spots[sine][1], v[1]);
    }
    ast_Cleanup(v[0]);
    ast_Cleanup(v[1]);
    return NULL;
}

bool steps_limit(pcas_ast_t *l, steps_t *out) {
    pcas_ast_t *v;

    out->n = 0;
    if(!isoptype(l, OP_LIMIT) || ast_ChildGet(l, 1)->type != NODE_SYMBOL || limit_side(l) == 2)
        return false;
    v = limit_real_limit(ast_ChildGet(l, 0), ast_ChildGet(l, 1), ast_ChildGet(l, 2), out, true, limit_side(l));
    if(v == NULL || pcas_cancelled) {
        ast_Cleanup(v);
        steps_free(out);
        return false;
    }
    ast_Cleanup(v);
    steps_shown(out);
    return true;
}
