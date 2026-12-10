#include "shared.h"

/*Fluxion: a /0, a 0^(negative) or a log of 0 somewhere in it*/
static bool undefined(pcas_ast_t *e) {
    pcas_ast_t *k;

    if(e == NULL || e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_DIV) && solve_is_zero(ast_ChildGet(e, 1)))
        return true;
    if(isoptype(e, OP_LOG) && (solve_is_zero(ast_ChildGet(e, 0)) || solve_is_zero(ast_ChildGet(e, 1))))
        return true; /*e^x = 0 came back as x = ln(0)*/
    if(isoptype(e, OP_POW) && solve_is_zero(ast_ChildGet(e, 0)) && is_negative_for_sure(ast_ChildGet(e, 1)))
        return true;
    for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
        if(undefined(k))
            return true;
    return false;
}

/*Fluxion: isolate undoes powers without asking, 1/x^2 = 0 came back as x = 1/0, -1/0. those go,
and when nothing's left there was no root*/
int solve_drop_undefined(pcas_ast_t **out, int n) {
    int i, k;

    for(i = k = 0; i < n; i++) {
        simplify(out[i], SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
        if(undefined(out[i]))
            ast_Cleanup(out[i]);
        else
            out[k++] = out[i];
    }
    for(i = k; i < n; i++)
        out[i] = NULL;
    return n > 0 ? k : n;
}

/*Fluxion: e^(1/2), the 1/2 folded or not*/
bool solve_half_power(pcas_ast_t *e) {
    pcas_ast_t *p;
    bool half;

    if(!isoptype(e, OP_POW) || (p = ast_Copy(ast_ChildGet(e, 1))) == NULL)
        return false;
    fold_number_divs(p);
    half = p->type == NODE_NUMBER && mp_rat_compare_value(p->op.num, 1, 2) == 0;
    ast_Cleanup(p);
    return half;
}

/*Fluxion: root put into expr, the equation as typed. simplify pulls i out of sqrt(-3x) and then sqrt(-3x) =
  4x checks out at x = -3/16, so it's the typed one. 1 it's 0 there, 0 it isn't (a decimal clearly off,
  or an i a real x cant make), -1 no telling. exact tries the full simplify for a yes when the float cant tell*/
int solve_checks_out(pcas_ast_t *expr, Symbol var, pcas_ast_t *root, bool exact) {
    pcas_ast_t *v = ast_Copy(expr), *sym = ast_MakeSymbol(var), *w = NULL;
    int out = -1;
    double re, im;

    if(v != NULL && sym != NULL) {
        substitute(v, sym, root);
        /*a complex float straight off the tree, principal roots. a simplify pulls an i out of
          sqrt(-3(-27+sqrt(153))/8), and the full one on a complex root was ~390 s on the calc*/
        if(solve_near_zero(v))
            out = 1;
        else {
            bool off = approx_complex(v, &re, &im) != 0;
            out = off ? 0 : -1;
            /*a real root where the float went complex or NaN gets the simplify too, (-1/8)^(-2/3) is 4 as the real cube root squared*/
            if(!has_imaginary_node(root) && (off ? root->type != NODE_SYMBOL && solve_has_root_of(expr, var) : exact) &&
               (w = ast_Copy(v)) != NULL && (simplify(w, SIMP_ALL), solve_is_zero(w)))
                out = 1;
        }
    }
    ast_Cleanup(v);
    ast_Cleanup(w);
    ast_Cleanup(sym);
    return out;
}

/*Fluxion: var under a root or in a power that isn't a whole number, where plugging back in can catch a wrong root*/
bool solve_has_root_of(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c, *p;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_ROOT) && has_symbol(e, var))
        return true;
    if(isoptype(e, OP_POW) && has_symbol(ast_ChildGet(e, 0), var)) {
        p = ast_ChildGet(e, 1);
        if(p->type != NODE_NUMBER || !mp_rat_is_integer(p->op.num))
            return true;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(solve_has_root_of(c, var))
            return true;
    return false;
}

/*Fluxion: v is 0 as far as a decimal can tell, next to the size of its terms. a float's 7 digits against
  100000100 left a 1 behind*/
bool solve_near_zero(pcas_ast_t *v) {
    pcas_ast_t *c;
    double re, im, tr, ti, size = 1;

    if(!approx_complex(v, &re, &im))
        return false;
    if(isoptype(v, OP_ADD)) /*|re| + |im| for a size, close enough for a tolerance*/
        for(c = ast_ChildGet(v, 0); c != NULL; c = c->next)
            if(approx_complex(c, &tr, &ti))
                size += (tr < 0 ? -tr : tr) + (ti < 0 ? -ti : ti);
    return (re < 0 ? -re : re) + (im < 0 ? -im : im) <= 1e-5 * size;
}

void solve_clear_roots(pcas_ast_t **out) {
    int i;

    for(i = 0; i < SOLVE_MAX && out[i] != NULL; i++) {
        ast_Cleanup(out[i]);
        out[i] = NULL;
    }
}

/*Fluxion: every log in e with var in its argument has an argument over 0 at root. -1 when one can't be told*/
static int logs_defined(pcas_ast_t *e, Symbol var, pcas_ast_t *root) {
    pcas_ast_t *c;
    int r = 1, k;

    if(e->type != NODE_OPERATOR)
        return 1;
    if(isoptype(e, OP_LOG) && has_symbol(ast_ChildGet(e, 1), var)) {
        pcas_ast_t *v = ast_Copy(ast_ChildGet(e, 1)), *sym = ast_MakeSymbol(var);
        double x;

        if(v == NULL || sym == NULL) {
            ast_Cleanup(v);
            ast_Cleanup(sym);
            return -1;
        }
        substitute(v, sym, root);
        if(!approx_double(v, &x))
            r = -1;
        else if(x <= 1e-9)
            r = 0;
        ast_Cleanup(v);
        ast_Cleanup(sym);
        if(r == 0)
            return 0;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
        k = logs_defined(c, var, root);
        if(k == 0)
            return 0;
        if(k < 0)
            r = -1;
    }
    return r;
}

/*Fluxion: the roots of a squared-up equation that still work in expr, or with logs set the ones that keep every log argument over 0. SOLVE_UNKNOWN if one cant be told*/
int solve_keep_checked(pcas_ast_t *expr, Symbol var, pcas_ast_t **out, int n, bool logs) {
    bool unsure = false;
    int i, k;

    if(n <= 0)
        return n;
    for(i = k = 0; i < n; i++) {
        int works = logs ? logs_defined(expr, var, out[i]) : solve_checks_out(expr, var, out[i], true);

        /*one it cant check could still be one (sqrt(3x+2) = 2x+3 has two complex ones), unknown beats a wrong false*/
        if(works < 0)
            unsure = true;
        if(works == 1)
            out[k++] = out[i];
        else
            ast_Cleanup(out[i]);
    }
    for(i = k; i < n; i++)
        out[i] = NULL;
    if(unsure) {
        solve_clear_roots(out);
        return SOLVE_UNKNOWN;
    }
    return k;
}

/*Fluxion: b with var as root, is it 0. light way first, a 0 there is real. the full simplify only when its identities could still find one*/
static bool zero_at(pcas_ast_t *b, Symbol var, pcas_ast_t *root) {
    pcas_ast_t *c = ast_Copy(b), *sym = ast_MakeSymbol(var);
    bool zero;

    if(c == NULL || sym == NULL) { /*oom*/
        ast_Cleanup(c);
        ast_Cleanup(sym);
        return false;
    }
    substitute(c, sym, root);
    simplify(c, SIMP_SOLVE);
    expand(c, EXP_ALL);
    simplify(c, SIMP_SOLVE);
    if(!solve_is_zero(c) && !solve_algebraic(c))
        simplify(c, SIMP_ALL);
    zero = solve_is_zero(c);
    ast_Cleanup(c);
    ast_Cleanup(sym);
    return zero;
}

/*Fluxion: some bottom in e (a/b or b^-k with var in it) is 0 at root. root NULL, any bottom with var in it*/
bool bottom_zero(pcas_ast_t *e, Symbol var, pcas_ast_t *root) {
    pcas_ast_t *k, *b = NULL;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_DIV))
        b = ast_ChildGet(e, 1);
    else if(isoptype(e, OP_POW) && ast_ChildGet(e, 1)->type == NODE_NUMBER && mp_rat_compare_zero(ast_ChildGet(e, 1)->op.num) < 0)
        b = ast_ChildGet(e, 0);
    if(b != NULL && has_symbol(b, var) && (root == NULL || zero_at(b, var, root)))
        return true;
    for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
        if(bottom_zero(k, var, root))
            return true;
    return false;
}
