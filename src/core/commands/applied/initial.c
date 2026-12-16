#ifndef FLX_NO_INITIAL

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/args.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"

#include <string.h>

/* initial( and its steps */

/* the antiderivative of e, worked out, no constant. NULL when it stays an integral */
static pcas_ast_t *antiderivative_of(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *i = applied_integral_of(ast_Copy(e), var, NULL, NULL);

    simplify(i, SIMP_ALL);
    if(pcas_cancelled || applied_has_op(i, OP_INTEGRAL)) {
        ast_Cleanup(i);
        return NULL;
    }
    return i;
}

/* steps page, the end of an initial value: F(a) + C = A with the point put in, then C. g1 is F, level is A - F(a) as it goes into f. f(a) = A goes on whatever line is last */
static void initial_tail(steps_t *st, pcas_ast_t *g1, pcas_ast_t *a, pcas_ast_t *y0, pcas_ast_t *level, Symbol var) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *c = ast_MakeSymbol(SYM_C), *worked = ast_Copy(level);
    step_t *l, *r;

    steps_rule(&st->line[st->n - 1], "f(a) = A");
    l = steps_eq_typed(st, ast_MakeBinary(OP_ADD, steps_plug_in(g1, x, a), ast_Copy(c)), ast_Copy(y0));
    simplify(worked, SIMP_ALL);
    steps_rule(l, "- F(a)");
    r = steps_eq(st, ast_Copy(c), worked); /* takes worked even when l didn't work out */
    if(l == NULL || r == NULL)
        steps_cut(st, 0);
    ast_Cleanup(c);
    ast_Cleanup(x);
}

/* steps page, order 1: g's integral with its own steps, then the tail. false when there's no page */
static bool initial_note(steps_t *st, pcas_ast_t *g, pcas_ast_t *g1, pcas_ast_t *a, pcas_ast_t *y0, pcas_ast_t *level, Symbol var) {
    pcas_ast_t *node = applied_integral_of(ast_Copy(g), var, NULL, NULL);
    bool ok = st->n == 0 && steps_calc(node, st);

    if(ok)
        initial_tail(st, g1, a, y0, level, var);
    ast_Cleanup(node);
    return ok && st->n > 0;
}

/* steps page, order 2 with f(a) = A, f'(a) = B: f' as an order 1 page (slope is the B - G1(a) of it), then f = the integral of that, folded, and its own tail. g2 is G2, level2 is A - F(a) */
static void initial2_note(steps_t *st, pcas_ast_t *g, pcas_ast_t *g1, pcas_ast_t *g2, pcas_ast_t *a, pcas_ast_t *y0, pcas_ast_t *dy0, pcas_ast_t *slope, pcas_ast_t *level2, Symbol var) {
    pcas_ast_t *f, *x, *d, *fp, *node, *both;
    step_t *l;

    if(!initial_note(st, g, g1, a, dy0, slope, var))
        return;
    steps_rule(&st->line[st->n - 1], "F + C");
    f = ast_MakeSymbol(SYM_F);
    x = ast_MakeSymbol((Symbol)var);
    d = ast_MakeOperator(OP_DERIV);
    ast_ChildAppend(d, ast_Copy(f));
    ast_ChildAppend(d, ast_Copy(x));
    ast_ChildAppend(d, ast_Copy(x));
    fp = ast_MakeBinary(OP_ADD, ast_Copy(g1), ast_Copy(slope));
    simplify(fp, SIMP_ALL);
    node = applied_integral_of(ast_Copy(fp), var, NULL, NULL);
    both = ast_MakeBinary(OP_ADD, ast_Copy(g2), ast_MakeBinary(OP_MULT, ast_Copy(slope), ast_Copy(x))); /* G2 + slope x, the integral of f' */
    simplify(both, SIMP_ALL);
    /* a failed steps_eq frees what it was given, and the || stopps the rest */
    if(steps_eq(st, d, fp) == NULL || (l = steps_eq(st, ast_Copy(f), ast_Copy(node))) == NULL || !applied_integrals_under(st, &node, 1) ||
       steps_eq(st, ast_Copy(f), ast_MakeBinary(OP_ADD, ast_Copy(both), ast_MakeSymbol(SYM_C))) == NULL) {
        steps_cut(st, 0);
    } else {
        steps_rule(l, "f = int f' dx");
        initial_tail(st, both, a, y0, level2, var);
    }
    ast_Cleanup(node);
    ast_Cleanup(both);
    ast_Cleanup(f);
    ast_Cleanup(x);
}

/* a 0 bottom, ln(0), or asin / acos of a number past 1, anywhere in e. what a value at a hole leaves behind */
static bool hole_in(pcas_ast_t *e) {
    pcas_ast_t *k, *b = NULL;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_DIV) || isoptype(e, OP_LOG))
        b = ast_ChildGet(e, 1);
    else if(isoptype(e, OP_POW) && ast_ChildGet(e, 1) != NULL && ast_ChildGet(e, 1)->type == NODE_NUMBER && mp_rat_compare_zero(ast_ChildGet(e, 1)->op.num) < 0)
        b = ast_ChildGet(e, 0);
    if(b != NULL && b->type == NODE_NUMBER && mp_rat_compare_zero(b->op.num) == 0)
        return true;
    if(isoptype(e, OP_SIN_INV) || isoptype(e, OP_COS_INV)) {
        b = ast_ChildGet(e, 0);
        if(b != NULL && b->type == NODE_NUMBER && (mp_rat_compare_value(b->op.num, 1, 1) > 0 || mp_rat_compare_value(b->op.num, -1, 1) < 0))
            return true;
    }
    for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
        if(hole_in(k))
            return true;
    return false;
}

/* e at a has a hole or an i in it */
static bool bad_value(pcas_ast_t *e, Symbol var, pcas_ast_t *a) {
    pcas_ast_t *v = value_at(e, var, a);
    bool bad = v != NULL && (hole_in(v) || has_imaginary_node(v));

    ast_Cleanup(v);
    return bad;
}

/* steps page for f'' = g with f(a) = A and f(b) = B: F twice, f = G + C x + K, both points put in, C and K solved for. the page is cut when something doesn't fit */
static void initial3_note(steps_t *st, pcas_ast_t *g, pcas_ast_t *g2, pcas_ast_t *a, pcas_ast_t *y0, pcas_ast_t *b, pcas_ast_t *y1, pcas_ast_t *slope, pcas_ast_t *level, Symbol var) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *f = ast_MakeSymbol(SYM_F), *form, *d, *left, *worked[2];
    step_t *l;
    int i;

    if(st->n > 0) {
        ast_Cleanup(x);
        ast_Cleanup(f);
        return;
    }
    d = ast_MakeOperator(OP_DERIV); /* the second *dih*rivative, the derivative of F' */
    ast_ChildAppend(d, ast_MakeOperator(OP_DERIV));
    ast_ChildAppend(ast_ChildGet(d, 0), ast_Copy(f));
    ast_ChildAppend(ast_ChildGet(d, 0), ast_Copy(x));
    ast_ChildAppend(ast_ChildGet(d, 0), ast_Copy(x));
    ast_ChildAppend(d, ast_Copy(x));
    ast_ChildAppend(d, ast_Copy(x));
    form = ast_Copy(g2);
    simplify_canonical_form(form, CANONICAL_ALL);
    form = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, form, ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_C), ast_Copy(x))), ast_MakeSymbol(SYM_K));
    l = steps_eq(st, d, ast_Copy(g));
    if(l == NULL) {
        steps_cut(st, 0);
        ast_Cleanup(form);
        ast_Cleanup(x);
        ast_Cleanup(f);
        return;
    }
    steps_rule(l, "f' = int f'' dx");
    steps_rule(l, "f = int f' dx");
    l = steps_eq_typed(st, ast_Copy(f), ast_Copy(form));
    for(i = 0; l != NULL && i < 2; i++) {
        if(i == 0)
            steps_rule(l, "f(a) = A, f(b) = B");
        left = steps_plug_in(form, x, i == 0 ? a : b);
        if(i == 0) {
            l = steps_eq_typed(st, left, ast_Copy(y0));
            if(l != NULL)
                l->list = true;
        } else {
            l->eq[1].left = left;
            l->eq[1].right = ast_Copy(y1);
            l->eqs = 2;
        }
    }
    if(l != NULL) {
        steps_rule(l, "C = ..., K = ...");
        worked[0] = ast_Copy(slope);
        worked[1] = ast_Copy(level);
        simplify(worked[0], SIMP_ALL);
        simplify(worked[1], SIMP_ALL);
        l = steps_eq(st, ast_MakeSymbol(SYM_C), worked[0]);
        if(l != NULL) {
            l->list = true;
            l->eq[1].left = ast_MakeSymbol(SYM_K);
            l->eq[1].right = worked[1];
            l->eqs = 2;
        } else {
            ast_Cleanup(worked[1]);
        }
    }
    if(l == NULL)
        steps_cut(st, 0);
    ast_Cleanup(form);
    ast_Cleanup(x);
    ast_Cleanup(f);
}

/* f from f' or f'' (order 1 or 2). c has a, A for f(a) = A, then for order 2 B for f'(a) = B or b, B for f(b) = B */
static ans_t *applied_initial(pcas_ast_t *g, int order, pcas_ast_t **c, int nc, Symbol var, const char **message) {
    pcas_ast_t *g1 = antiderivative_of(g, var), *g2 = NULL, *slope = NULL, *f = NULL, *level;
    ans_t *out = NULL;
    bool bad;

    if(g1 != NULL && order == 2)
        g2 = antiderivative_of(g1, var);
    if(g1 == NULL || (order == 2 && g2 == NULL)) {
        if(!pcas_cancelled)
            *message = "no integral";
        ast_Cleanup(g1);
        return NULL;
    }
    /* ln|x| at 0, 1/sqrt(x) at -4 would put an i in the constant. f' having a hole is fine, 2sqrt(x) is f' = x^(-1/2) from 0 */
    if(order == 1)
        bad = bad_value(g1, var, c[0]);
    else /* f(a) is g2 at a, then f'(a) is g1 at a or f(b) is g2 at b */
        bad = bad_value(g2, var, c[0]) || (nc == 3 ? bad_value(g1, var, c[0]) : bad_value(g2, var, c[2]));
    if(bad) {
        *message = "F: undefined there";
        ast_Cleanup(g1);
        ast_Cleanup(g2);
        return NULL;
    }
    if(order == 1) {
        level = minus(ast_Copy(c[1]), value_at(g1, var, c[0]));
        f = ast_MakeBinary(OP_ADD, g1, level); /* takes both, the note still reads them */
        if(applied_rec != NULL)
            initial_note(applied_rec, g, g1, c[0], c[1], level, var);
    } else {
        if(nc == 3)
            slope = minus(ast_Copy(c[2]), value_at(g1, var, c[0]));
        else if(ast_Compare(c[0], c[2]))
            *message = "points: equal";
        else /* (B - A - (G(b) - G(a))) / (b - a) */
            slope = ast_MakeBinary(OP_DIV, minus(minus(ast_Copy(c[3]), ast_Copy(c[1])), minus(value_at(g2, var, c[2]), value_at(g2, var, c[0]))),
                                   minus(ast_Copy(c[2]), ast_Copy(c[0])));
        if(slope != NULL) {
            level = minus(minus(ast_Copy(c[1]), value_at(g2, var, c[0])), ast_MakeBinary(OP_MULT, ast_Copy(slope), ast_Copy(c[0])));
            if(applied_rec != NULL && nc == 3)
                initial2_note(applied_rec, g, g1, g2, c[0], c[1], c[2], slope, level, var);
            else if(applied_rec != NULL && nc == 4)
                initial3_note(applied_rec, g, g2, c[0], c[1], c[2], c[3], slope, level, var);
            f = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, g2, ast_MakeBinary(OP_MULT, slope, ast_MakeSymbol((Symbol)var))), level);
            g2 = NULL;
        }
        ast_Cleanup(g1);
        ast_Cleanup(g2);
    }
    if(f != NULL) {
        steps_t *page = applied_rec;

        applied_rec = NULL; /* f has no integral left, integral_answer would start the page over with it */
        out = applied_integral_answer("f =", f, message);
        applied_rec = page;
        if(applied_rec != NULL && applied_rec->n > 0 && out != NULL) {
            steps_rule(&applied_rec->line[applied_rec->n - 1], "F + C");
            if(steps_eq(applied_rec, ast_MakeSymbol(SYM_F), ast_Copy(f)) == NULL)
                steps_cut(applied_rec, 0);
        }
        ast_Cleanup(f);
    }
    return out;
}

/* f(a) = A cut in place into a and A. false (and untouched) when it isn't one */
static bool value_cut(char *s, char **a, char **val) {
    char *p;
    int depth = 0;
    bool apply = strncmp(s, "apply(F,", 8) == 0; /* what the editor writes for f(a) */

    if(!apply && (s[0] != 'F' || s[1] != '('))
        return false;
    for(p = s + (apply ? 5 : 1); *p != '\0'; p++) {
        if(*p == '(')
            depth++;
        else if(*p == ')' && --depth == 0)
            break;
    }
    if(*p != ')' || p[1] != '=')
        return false;
    *a = s + (apply ? 8 : 2);
    *p = '\0';
    *val = p + 2;
    return true;
}

/* initial(g, (a, A)) is (g, 1, a, A) and initial(g, (a, A), (b, B)) is (g, 2, a, A, b, B). new count, n when it isn't that form */
static int initial_points(char **piece, int n) {
    int k = 0, m, i;

    while(k < 2 && 1 + k < n && piece[1 + k][0] == '(')
        k++;
    if(k == 0)
        return n;
    m = args_tuples(piece, n, ARGS_MAX + 1);
    if(m != n + k) /* a point that isn't two numbers */
        return n;
    for(i = m; i > 1; i--)
        piece[i] = piece[i - 1];
    piece[1] = (char *)(k == 1 ? "1" : "2");
    return m + 1;
}

/* initial(g, f(a) = A) is (g, 1, a, A) and initial(g, f(a) = A, f(b) = B) is (g, 2, a, A, b, B), the letter on the end stays. new count */
static int applied_initial_forms(char **piece, int n) {
    char *at[2], *val[2], *out[ARGS_MAX + 1];
    int k = 0, m = 0, i;

    while(k < 2 && 1 + k < n && value_cut(piece[1 + k], &at[k], &val[k]))
        k++;
    if(k == 0)
        return initial_points(piece, n);
    out[m++] = piece[0];
    out[m++] = (char *)(k == 1 ? "1" : "2");
    for(i = 0; i < k; i++) {
        out[m++] = at[i];
        out[m++] = val[i];
    }
    for(i = 1 + k; i < n; i++)
        out[m++] = piece[i];
    memcpy(piece, out, (size_t)m * sizeof out[0]);
    return m;
}

static ans_t *initial_calc(applied_job_t *j) {
    double order;

    /* f' takes a, A. f'' takes a, A, B or a, A, b, B */
    if(!approx_double(j->a[1], &order) || !((order == 1 && j->parsed == 4) || (order == 2 && (j->parsed == 5 || j->parsed == 6)))) {
        *j->message = applied_initial_cmd.usage;
        return NULL;
    }
    return applied_initial(j->a[0], (int)order, j->a + 2, j->parsed - 2, j->var, j->message);
}

const applied_cmd_t applied_initial_cmd = { "initial", "initial(g, f(a)=A [,f(b)=B])", 4, 7, LETTER_INITIAL, false, false, applied_initial_forms, NULL, NULL, initial_calc };

#endif
