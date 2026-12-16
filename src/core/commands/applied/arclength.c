#if !defined(FLX_NO_ARCLENGTH) || !defined(FLX_NO_SURFACE)

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/values.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"

#include <math.h>

/* arclength( and surface( */

/* f at a + (b - a) i / n as a number, false when it isn't one */
static bool sample_between(pcas_ast_t *f, Symbol var, pcas_ast_t *a, pcas_ast_t *b, int i, int n, double *v) {
    pcas_ast_t *at = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, minus(ast_Copy(b), ast_Copy(a)), ast_MakeInt(i)), ast_MakeInt(n))), *e = value_at(f, var, at);
    bool ok = e != NULL && approx_double(e, v);

    ast_Cleanup(at);
    ast_Cleanup(e);
    return ok;
}

/* the integral node still has no answer once it's worked out, e itself isn't touched */
static bool stays_integral(pcas_ast_t *e) {
    pcas_ast_t *t = ast_Copy(e);
    bool stays;

    simplify(t, SIMP_ALL);
    stays = has_operator(t, OP_INTEGRAL);
    ast_Cleanup(t);
    return stays;
}

/* abs(u) with a letter in it becomes u or -u when u keeps one sign on [a, b] */
static void drop_abs(pcas_ast_t *e, Symbol var, pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *c, *u;
    double v = 0, sign = 0;
    int i;
    bool same = true;

    if(e == NULL || e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        drop_abs(c, var, a, b);
    if(!isoptype(e, OP_ABS) || !has_symbol(e, var))
        return;
    u = ast_ChildGet(e, 0);
    for(i = 1; i < 10 && same; i++) { /* inisde, so a sign change right at an end doesn't count */
        same = sample_between(u, var, a, b, i, 10, &v) && (sign == 0 || v * sign >= 0);
        if(fabs(v) > 1e-9)
            sign = v;
    }
    if(!same || sign == 0)
        return;
    u = ast_Copy(u);
    replace_node(e, sign > 0 ? u : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), u));
}

/* p -> c a^2 when it's a perfect square in var, the a from Euclid on p and p'. false and untouched when it isn't */
static bool square_form(pcas_ast_t *p, Symbol var) {
    pcas_ast_t *x, *y, *r, *sq, *q = NULL;
    bool exact = false, ok = false;
    int step, deg = poly_degree(p, var, NULL);

    if(deg < 2 || deg % 2 || deg > 12) /* a square has even degree. Euclid's coefficients blow up past 12, 2.9 s at degree 22 on the PC */
        return false;
    x = ast_Copy(p);
    y = derive(p, var, 1);
    for(step = 0; step < 24 && !pcas_cancelled && y != NULL && !is_ast_int(y, 0); step++) {
        simplify(y, SIMP_ALL);
        r = is_ast_int(y, 0) ? NULL : poly_remainder(x, y, var);
        ast_Cleanup(x);
        x = y;
        y = r;
        if(r != NULL) {
            expand(y, EXP_ALL);
            simplify(y, SIMP_ALL);
        }
    }
    if(y != NULL && is_ast_int(y, 0) && poly_degree(x, var, NULL) > 0) {
        sq = ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(2));
        expand(sq, EXP_ALL);
        simplify(sq, SIMP_ALL);
        q = poly_quotient(p, sq, var, &exact);
        ast_Cleanup(sq);
        if(q != NULL && exact && q->type == NODE_NUMBER && mp_rat_compare_zero(q->op.num) > 0) {
            replace_node(p, ast_MakeBinary(OP_MULT, q, ast_MakeBinary(OP_POW, x, ast_MakeInt(2))));
            ok = true;
            q = x = NULL;
        }
    }
    ast_Cleanup(q);
    ast_Cleanup(x);
    ast_Cleanup(y);
    return ok;
}

/* the length of f from a to b, or with surface the area of it turned about the x axis. the integral set up above the answer */
static ans_t *applied_curve_length(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, bool surface, const char **message) {
    pcas_ast_t *d, *root, *e, *x, *setup;
    double lo, hi, v;
    ans_t *col = NULL, *out;
    bool ok;
    int i;

    if(!approx_double(a, &lo) || !approx_double(b, &hi)) {
        *message = "ends: numbers";
        return NULL;
    }
    if(lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    x = ast_MakeSymbol((Symbol)var);
    ok = x != NULL && defined_across(f, x, a, b);
    ast_Cleanup(x);
    if(!ok) {
        *message = "f: break in [a,b]";
        return NULL;
    }
    for(i = 0; surface && i <= 20; i++) /* the area formula wants f over the axis */
        if(!sample_between(f, var, a, b, i, 20, &v) || v < -1e-9) {
            *message = "f: >= 0";
            return NULL;
        }
    d = derive(f, var, 1);
    if(d == NULL)
        return NULL;
    root = ast_MakeBinary(OP_POW, ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_POW, ast_Copy(d), ast_MakeInt(2))), ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)));
    setup = applied_integral_of(surface ? ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_PI)), ast_MakeBinary(OP_MULT, ast_Copy(f), ast_Copy(root))) : ast_Copy(root), var, a, b);
    ast_Cleanup(root);
    /* 1 + f'^2 over one bottom with the top factored, so a perfect square comes out of the root as abs(u) */
    root = ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_POW, d, ast_MakeInt(2)));
    expand(root, EXP_ALL);
    simplify(root, SIMP_ALL);
    comdenom(root, true);
    if(root != NULL) /* oom */
        square_form(isoptype(root, OP_DIV) ? ast_ChildGet(root, 0) : root, var);
    root = ast_MakeBinary(OP_POW, root, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)));
    simplify(root, SIMP_ALL);
    drop_abs(root, var, a, b);
    e = surface ? ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_PI)), ast_MakeBinary(OP_MULT, ast_Copy(f), root)) : root;
    e = applied_integral_of(e, var, a, b);
    /* f >= 0 here so f sqrt(1 + f'^2) = sqrt(f^2 + f^2 f'^2), sqrt(x) sqrt(1 + 1/(4x)) becomes sqrt(x + 1/4) */
    if(surface && e != NULL && stays_integral(e)) {
        pcas_ast_t *g = derive(f, var, 1), *merged = NULL;

        if(g != NULL)
            merged = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_PI)),
                                    ast_MakeBinary(OP_POW, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(f), ast_MakeInt(2)), ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_Copy(f), ast_MakeInt(2)), ast_MakeBinary(OP_POW, g, ast_MakeInt(2)))),
                                                   ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2))));
        if(merged != NULL) {
            expand(merged, EXP_ALL);
            simplify(merged, SIMP_ALL);
            merged = applied_integral_of(merged, var, a, b);
        }
        if(merged != NULL && !stays_integral(merged)) {
            ast_Cleanup(e);
            e = merged;
        } else {
            ast_Cleanup(merged);
        }
    }
    if(applied_rec != NULL && applied_rec->n == 0 && steps_command(STEPS_DERIV, f, NULL, 0, var, applied_rec)) {
        steps_rule(&applied_rec->line[applied_rec->n - 1], surface ? "S = int 2 pi f sqrt(1 + f'^2) dx" : "L = int sqrt(1 + f'^2) dx");
        applied_rec_base = applied_rec->n;
    }
    out = applied_integral_answer(surface ? "S =" : "L =", e, message);
    if(out == NULL && !pcas_cancelled && integral_numeric(e, &v)) { /* no antiderivative, ln(sin(x)) on 1 to 2 */
        out = labelled_ans(surface ? "S =" : "L =", numeric_value_ans(v));
        *message = NULL;
    }
    if(out != NULL) {
        col = ans_col(0);
        ans_add(col, labelled_ans("set up", value_ans(setup)));
        ans_add(col, out);
    }
    ast_Cleanup(setup);
    ast_Cleanup(e);
    return col;
}

#ifndef FLX_NO_ARCLENGTH
static ans_t *arclength_calc(applied_job_t *j) {
    return applied_curve_length(j->a[0], j->a[1], j->a[2], j->var, false, j->message);
}

const applied_cmd_t applied_arclength_cmd = { "arclength", "arclength(f, a<=x<=b)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, arclength_calc };
#endif

#ifndef FLX_NO_SURFACE
static ans_t *surface_calc(applied_job_t *j) {
    return applied_curve_length(j->a[0], j->a[1], j->a[2], j->var, true, j->message);
}

const applied_cmd_t applied_surface_cmd = { "surface", "surface(f, a<=x<=b)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, surface_calc };
#endif

#endif
