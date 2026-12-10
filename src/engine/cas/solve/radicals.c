#include "shared.h"

/*Fluxion: sqrt(3x+2) = 2x+3, var under a sqrt and outside it. c sqrt(u) + rest = 0 squared is c^2 u = rest^2.
  that also has the roots of c sqrt(u) = -rest, so each root gets plugged back into expr and the ones that dont come out 0 go. u linear only, system.c does its own sqrt(x^2+9999)*/
int solve_solve_root_away(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex) {
    static int depth;
    pcas_ast_t *t, *f, *term = NULL, *root = NULL, *sq;
    coefs_t p;
    bool linear;
    int n, seen = 1;

    if(!isoptype(e, OP_ADD))
        return SOLVE_UNKNOWN;
    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next) {
        pcas_ast_t *r = solve_half_power(t) ? t : NULL;

        if(isoptype(t, OP_MULT))
            for(f = ast_ChildGet(t, 0); f != NULL; f = f->next)
                if(solve_half_power(f))
                    r = f;
        if(r != NULL && has_symbol(ast_ChildGet(r, 0), var)) {
            if(term != NULL && ++seen > 2) /*two is fine, squarring one off leaves the other once*/
                return SOLVE_UNKNOWN;
            if(term == NULL) {
                term = t;
                root = r;
            }
        }
    }
    if(term == NULL)
        return SOLVE_UNKNOWN;
    linear = solve_read_poly(ast_ChildGet(root, 0), var, &p);
    if(linear) {
        linear = p.deg == 1;
        solve_coefs_free(&p);
    }
    if(!linear)
        return SOLVE_UNKNOWN;

    sq = ast_MakeBinary(OP_ADD,
            ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, term == root ? ast_MakeInt(1) : rest_of(term, root, OP_MULT), ast_MakeInt(2)),
                           ast_Copy(ast_ChildGet(root, 0))),
            ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, rest_of(e, term, OP_ADD), ast_MakeInt(2))));
    if(sq == NULL)
        return SOLVE_UNKNOWN;
    depth++;
    n = depth > 4 ? SOLVE_UNKNOWN : solve_ex(sq, var, out, complex); /*sqrt(x) + x^(1/4) = 2 squares into itself*/
    depth--;
    ast_Cleanup(sq);

    if(n == SOLVE_ALL) /*squared up, sqrt(x^2) + x = 0 is x^2 = x^2 and only holds below 0*/
        return SOLVE_UNKNOWN;
    return solve_keep_checked(expr, var, out, n, false);
}

/*the denominators of the fractional powers of var in e, lcm'd. 1 for none, 0 for var anywhere else (insidde a function, a bare var is fine). x^(2/3) and sqrt(x)*/
static int power_den(pcas_ast_t *e, Symbol var, int q) {
    pcas_ast_t *c;
    double v;
    int d;

    if(e->type != NODE_OPERATOR)
        return q;
    if(isoptype(e, OP_POW) && ast_ChildGet(e, 0)->type == NODE_SYMBOL && ast_ChildGet(e, 0)->op.symbol == var && !has_symbol(ast_ChildGet(e, 1), var)) {
        if(!approx_double(ast_ChildGet(e, 1), &v))
            return 0;
        for(d = 1; d <= 6 && fabs(v * d - floor(v * d + 0.5)) > 1e-9; d++)
            ;
        return d > 6 ? 0 : q / (int)gcd_small(q, d) * d;
    }
    if(isoptype(e, OP_ROOT) && ast_ChildGet(e, 1)->type == NODE_SYMBOL && ast_ChildGet(e, 1)->op.symbol == var && approx_double(ast_ChildGet(e, 0), &v) && v >= 2 && v <= 6 && v == floor(v))
        return q / (int)gcd_small(q, (long)v) * (int)v;
    if(!isoptype(e, OP_ADD) && !isoptype(e, OP_MULT) && !isoptype(e, OP_DIV) && !isoptype(e, OP_POW) && !isoptype(e, OP_ROOT) && has_symbol(e, var))
        return 0;
    for(c = ast_ChildGet(e, 0); c != NULL && q > 0; c = c->next)
        q = power_den(c, var, q);
    return q;
}

/*x^(p/q) and sqrt(x) become u^(pQ/q), a bare x u^Q, in place*/
static void powers_to_u(pcas_ast_t *e, Symbol var, Symbol u, int Q) {
    pcas_ast_t *c;
    double v;

    if(e->type == NODE_SYMBOL) {
        if(e->op.symbol == var)
            replace_node(e, ast_MakeBinary(OP_POW, ast_MakeSymbol(u), ast_MakeInt(Q)));
        return;
    }
    if(e->type != NODE_OPERATOR)
        return;
    if(isoptype(e, OP_POW) && ast_ChildGet(e, 0)->type == NODE_SYMBOL && ast_ChildGet(e, 0)->op.symbol == var && approx_double(ast_ChildGet(e, 1), &v)) {
        replace_node(e, ast_MakeBinary(OP_POW, ast_MakeSymbol(u), ast_MakeInt((long)floor(v * Q + 0.5))));
        return;
    }
    if(isoptype(e, OP_ROOT) && ast_ChildGet(e, 1)->type == NODE_SYMBOL && ast_ChildGet(e, 1)->op.symbol == var && approx_double(ast_ChildGet(e, 0), &v) && v > 0) {
        replace_node(e, ast_MakeBinary(OP_POW, ast_MakeSymbol(u), ast_MakeInt((long)(Q / v + 0.5))));
        return;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        powers_to_u(c, var, u, Q);
}

/*Fluxion: x^(2/3) - x^(1/3) - 2 = 0 and sqrt(x) - 3x^(1/4) + 2 = 0, u = x^(1/Q) with Q the lcm of the bottoms. x = u^Q for each root, a negative u only for an odd Q, and each one checked as a real number in the equation*/
int solve_solve_fraction_powers(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out) {
    pcas_ast_t *c, *vs, *roots[SOLVE_MAX] = {NULL}, *r;
    Symbol u;
    double uv, xv, fv;
    int Q = power_den(e, var, 1), nr, n = 0, i;

    if(Q < 2 || Q > 6 || !has_symbol(e, var))
        return SOLVE_UNKNOWN;
    for(u = SYM_Z; u > SYM_A && (u == var || has_symbol(e, u)); u--)
        ;
    c = ast_Copy(e);
    vs = ast_MakeSymbol(var);
    if(c == NULL || vs == NULL) {
        ast_Cleanup(c);
        ast_Cleanup(vs);
        return SOLVE_UNKNOWN;
    }
    powers_to_u(c, var, u, Q);
    if(has_symbol(c, var)) {
        ast_Cleanup(c);
        ast_Cleanup(vs);
        return SOLVE_UNKNOWN;
    }
    simplify(c, SIMP_SOLVE);
    nr = pcas_cancelled ? SOLVE_UNKNOWN : solve_ex(c, u, roots, false);
    ast_Cleanup(c);
    for(i = 0; i < nr && n < SOLVE_MAX && !pcas_cancelled; i++) {
        if(!approx_double(roots[i], &uv) || (Q % 2 == 0 && uv < 0))
            continue;
        r = ast_MakeBinary(OP_POW, ast_Copy(roots[i]), ast_MakeInt(Q));
        if(r == NULL)
            break;
        simplify(r, SIMP_ALL);
        if(approx_double(r, &xv) && number_at(expr, vs, xv, &fv) && fabs(fv) < 1e-6 * (1 + fabs(xv)))
            out[n++] = r;
        else
            ast_Cleanup(r);
    }
    for(i = 0; i < nr; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(vs);
    return n == 0 ? SOLVE_UNKNOWN : n;
}
