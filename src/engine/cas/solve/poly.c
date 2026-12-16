#include "shared.h"

/*Fluxion: just + * / ^ and roots, no functions, logs, e or powers of a negative*/
bool solve_algebraic(pcas_ast_t *e) {
    pcas_ast_t *child;

    if(e->type == NODE_SYMBOL)
        return e->op.symbol != SYM_EULER;
    if(e->type == NODE_OPERATOR) {
        if(optype(e) > OP_ROOT)
            return false;
        if(isoptype(e, OP_POW) && is_negative_for_sure(ast_ChildGet(e, 0)))
            return false; /*(-8)^(1/3) = -2 and (-4)^(1/2) = 2i only happen in SIMP_ALL*/
        for(child = e->op.operator.base; child != NULL; child = child->next)
            if(!solve_algebraic(child))
                return false;
    }
    return true;
}

/*splits a term into coefficient * var^k: the factors without var go into coef (a
product), *k counts the powers of var. false for anything else with var in it:
sin(X), 1/X, X^Y.*/
static bool split_term(pcas_ast_t *e, Symbol var, pcas_ast_t *solve_coef, int *k) {
    pcas_ast_t *child;

    if(!has_symbol(e, var)) {
        ast_ChildAppend(solve_coef, ast_Copy(e));
        return true;
    }

    if(e->type == NODE_SYMBOL) {
        (*k)++;
        return true;
    }

    if(isoptype(e, OP_MULT)) {
        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
            if(!split_term(child, var, solve_coef, k))
                return false;
        return true;
    }

    if(isoptype(e, OP_DIV) && !has_symbol(ast_ChildGet(e, 1), var)) {
        pcas_ast_t *top = ast_MakeOperator(OP_MULT);
        bool ok;

        ast_ChildAppend(top, ast_MakeInt(1));
        ok = split_term(ast_ChildGet(e, 0), var, top, k);
        ast_ChildAppend(solve_coef, ast_MakeBinary(OP_DIV, top, ast_Copy(ast_ChildGet(e, 1))));
        return ok;
    }

    if(isoptype(e, OP_POW)) {
        pcas_ast_t *base = ast_ChildGet(e, 0), *exp = ast_ChildGet(e, 1);
        mp_small num, den;

        if(base->type == NODE_SYMBOL && exp->type == NODE_NUMBER
           && mp_rat_to_ints(exp->op.num, &num, &den) == MP_OK && den == 1 && num >= 1 && num <= 64) {
            *k += (int)num;
            return true;
        }
    }

    return false;
}

void solve_coefs_free(coefs_t *p) {
    int i;

    for(i = 0; i < 3; i++) {
        if(p->c[i] != NULL)
            ast_Cleanup(p->c[i]);
        p->c[i] = NULL;
    }
    if(p->lead != NULL)
        ast_Cleanup(p->lead);
    p->lead = NULL;
}

static bool read_term(pcas_ast_t *term, Symbol var, coefs_t *p) {
    pcas_ast_t *solve_coef = ast_MakeOperator(OP_MULT), *copy;
    int k = 0;

    if(pcas_cancelled || solve_coef == NULL) { /*oom, or already unwinding*/
        ast_Cleanup(solve_coef);
        return false;
    }
    ast_ChildAppend(solve_coef, ast_MakeInt(1));
    if(!split_term(term, var, solve_coef, &k)) {
        ast_Cleanup(solve_coef);
        return false;
    }
    simplify(solve_coef, SIMP_SOLVE);
    fold_number_divs(solve_coef); /*1/2 is a number, not a tree, or x^2/2 isn't "numeric"*/

    if(k > p->deg) {
        p->deg = k;
        ast_Cleanup(p->lead);
        p->lead = ast_MakeOperator(OP_ADD);
    }
    if(k == p->deg && ast_ChildAppend(p->lead, copy = ast_Copy(solve_coef)) != E_SUCCESS)
        ast_Cleanup(copy); /*oom, no lead to hang it on*/
    if(solve_coef->type != NODE_NUMBER)
        p->numeric = false;

    if(k > 2) {
        ast_Cleanup(solve_coef);
    } else {
        if(p->c[k] == NULL)
            p->c[k] = ast_MakeOperator(OP_ADD);
        if(ast_ChildAppend(p->c[k], solve_coef) != E_SUCCESS)
            ast_Cleanup(solve_coef);
    }
    return true;
}

/*reads e (simplified and expanded) as a polynomial in var. false if it isn't one.*/
bool solve_read_poly(pcas_ast_t *e, Symbol var, coefs_t *p) {
    pcas_ast_t *term;
    bool ok = true;
    int i;

    p->deg = 0;
    p->numeric = true;
    p->lead = ast_MakeOperator(OP_ADD);
    for(i = 0; i < 3; i++)
        p->c[i] = NULL;

    if(e == NULL || pcas_cancelled || p->lead == NULL) { /*oom, or already unwinding*/
        solve_coefs_free(p);
        return false;
    }

    if(isoptype(e, OP_ADD)) {
        for(term = ast_ChildGet(e, 0); ok && term != NULL; term = term->next)
            ok = read_term(term, var, p);
    } else {
        ok = read_term(e, var, p);
    }

    if(!ok) {
        solve_coefs_free(p);
        return false;
    }

    for(i = 0; i < 3; i++)
        if(p->c[i] != NULL)
            simplify(p->c[i], SIMP_SOLVE);
    simplify(p->lead, SIMP_SOLVE);
    if(pcas_cancelled) { /*coefs half simplified, nobody downstream can read those*/
        solve_coefs_free(p);
        return false;
    }
    return true;
}

/*expr left alone, a copy gets simplified and expanded first*/
static bool read_copy(pcas_ast_t *expr, Symbol var, coefs_t *p) {
    pcas_ast_t *e = ast_Copy(expr);
    bool ok;

    if(e == NULL)
        return false;
    simplify(e, SIMP_SOLVE);
    expand(e, EXP_ALL);
    simplify(e, SIMP_SOLVE);
    ok = !pcas_cancelled && solve_read_poly(e, var, p);
    ast_Cleanup(e);
    return ok;
}

int poly_degree(pcas_ast_t *expr, Symbol var, pcas_ast_t **lead) {
    coefs_t p;
    int deg;

    if(!read_copy(expr, var, &p))
        return -1;
    deg = p.deg;
    if(lead != NULL) {
        *lead = p.lead;
        p.lead = NULL;
    }
    solve_coefs_free(&p);
    return deg;
}

int poly_coefs(pcas_ast_t *expr, Symbol var, pcas_ast_t *c[3]) {
    coefs_t p;
    int i;

    for(i = 0; i < 3; i++)
        c[i] = NULL;
    if(!read_copy(expr, var, &p))
        return -1;
    for(i = 0; i < 3; i++) {
        c[i] = p.c[i];
        p.c[i] = NULL;
    }
    solve_coefs_free(&p);
    return p.deg;
}

/*the coef as a tree, 0 when its missing*/
pcas_ast_t *solve_coef(coefs_t *p, int k) {
    return p->c[k] != NULL ? ast_Copy(p->c[k]) : ast_MakeInt(0);
}

/*the coef as a plain number if it is one (or missing, 0). false if it's letters*/
bool solve_coef_small(coefs_t *p, int i, long *v) {
    mp_small n, den;

    if(p->c[i] == NULL) {
        *v = 0;
        return true;
    }
    if(p->c[i]->type != NODE_NUMBER || mp_rat_to_ints(p->c[i]->op.num, &n, &den) != MP_OK || den != 1)
        return false;
    *v = n;
    return true;
}

/*a numeric coef as one rational, missing is 0. normalize can leave it as a/b so
that too. false for anything else*/
bool solve_coef_rat(pcas_ast_t *e, mp_rat r) {
    if(e == NULL) {
        mp_rat_zero(r);
        return true;
    }
    if(e->type == NODE_NUMBER)
        return mp_rat_copy(e->op.num, r) == MP_OK;
    if(isoptype(e, OP_DIV) && ast_ChildLength(e) == 2 /*oom leaves a child out*/
       && ast_ChildGet(e, 0)->type == NODE_NUMBER && ast_ChildGet(e, 1)->type == NODE_NUMBER
       && !solve_is_zero(ast_ChildGet(e, 1)))
        return mp_rat_div(ast_ChildGet(e, 0)->op.num, ast_ChildGet(e, 1)->op.num, r) == MP_OK;
    return false;
}

/*x^2/2 - x/2 - 15 = 0 times 2, so factor() gets whole numbers to work with (it
  can't read a fraction node as a coefficient). lcm of the number denominators
  of the terms, then expand the lot. the roots don't change, it's = 0*/
void solve_clear_denominators(pcas_ast_t **e) {
    pcas_ast_t *x = *e, *term;
    mp_rat l = num_FromInt(1);

    if(l == NULL)
        return;
    for(term = isoptype(x, OP_ADD) ? ast_ChildGet(x, 0) : x; term != NULL; term = term == x ? NULL : term->next) {
        pcas_ast_t *den = isoptype(term, OP_DIV) ? ast_ChildGet(term, 1) : NULL;

        if(den != NULL && den->type == NODE_NUMBER && mp_rat_is_integer(den->op.num))
            mp_int_lcm(&l->num, &den->op.num->num, &l->num);
    }
    if(mp_rat_compare_value(l, 1, 1) > 0) {
        *e = ast_MakeBinary(OP_MULT, ast_MakeNumber(num_Copy(l)), *e); /*Fluxion: an oom here freed the old one, NULL and cancelled*/
        if(*e != NULL) {
            expand(*e, EXP_ALL);
            simplify(*e, SIMP_SOLVE);
        }
    }
    num_Cleanup(l);
}
