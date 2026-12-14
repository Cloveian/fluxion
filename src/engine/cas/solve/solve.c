#include "shared.h"

/*
    Fluxion: solve(), not in PineappleCAS.

    solves e = 0 for one variable over the reals, like the nspire's solve(). solve_ex
    with complex on is more its csolve(): quadratics give their complex roots too.
      var gone after simplifying   every value (0 = 0) or none (1 = 0)
      linear in var                var = -b/a. a and b can have other variables in them
      polynomial with numbers      factored (factor.c), then each factor: linear, a
                                   quadratic by the formula, or a cubic by cardano / the
                                   cos form, or a var^4 / var^6 with only even powers as
                                   one of those in var^2. any other quartic or higher
                                   factor left over means it can't be solved (yet), never
                                   a partial answer.

    Your mom
*/

bool has_symbol(const pcas_ast_t *e, Symbol s) {
    const pcas_ast_t *child;

    if(e == NULL) /*oom*/
        return false;
    if(e->type == NODE_SYMBOL)
        return e->op.symbol == s;
    if(e->type == NODE_OPERATOR)
        for(child = e->op.operator.base; child != NULL; child = child->next)
            if(has_symbol(child, s))
                return true;
    return false;
}

bool solve_is_zero(pcas_ast_t *e) {
    return e == NULL || is_ast_int(e, 0);
}

/*cbrt((a + b sqrt(m)) / d) as c cbrt(a' + b' sqrt(m)) / d, whole numbers inside.
the full simplify hangs on cbrt(sqrt(93)/18 - 1/2) - cbrt(sqrt(93)/18 + 1/2), the
canonical form (the app runs it to show the answer) goes round and round in gcd().
with the inside whole it doesnt, at least on the ones i tried. NULL if a number
gets too big for a long*/
pcas_ast_t *solve_cbrt_surd(mp_small a, mp_small b, mp_small m, mp_small d) {
    mp_small dd, g, c;

    if(!solve_mul_small(d, d, &dd) || !solve_mul_small(a, dd, &a) || !solve_mul_small(b, dd, &b))
        return NULL;
    g = gcd_small(a, b);
    c = solve_take_powers(&g, 3);
    a /= c * c * c;
    b /= c * c * c;
    return ast_MakeBinary(OP_DIV,
        ast_MakeBinary(OP_MULT, ast_MakeInt(c),
            ast_MakeBinary(OP_ROOT, ast_MakeInt(3),
                ast_MakeBinary(OP_ADD, ast_MakeInt(a),
                    ast_MakeBinary(OP_MULT, ast_MakeInt(b), ast_MakeBinary(OP_POW, ast_MakeInt(m), ast_MakeNumber(num_FromFraction(1, 2))))))),
        ast_MakeInt(d));
}

/*not a polynomial in the variable, but it only turns up once: y = 2^x, sqrt(x) = 2,
1/x = 2. so peel whatever's wrapped round it, one layer at a time, mirroring each
layer onto the other side. an even power gives both signs (all n under csolve). trig gives the first
answer only, the rest of those is the trig solving item*/

static int count_var(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c;
    int n = 0;

    if(e->type == NODE_SYMBOL)
        return e->op.symbol == var;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            n += count_var(c, var);
    return n;
}

/*the other children of e, copied, as a sum or a product*/
pcas_ast_t *rest_of(pcas_ast_t *e, pcas_ast_t *skip, OperatorType op) {
    pcas_ast_t *r = ast_MakeOperator(op), *c;

    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(c != skip)
            ast_ChildAppend(r, ast_Copy(c));
    return r;
}

/*the children of e that aren't in, under e's own operator. one left is just itself*/
pcas_ast_t *others(pcas_ast_t *e, pcas_ast_t *in) {
    pcas_ast_t *out = rest_of(e, in, optype(e)), *only;

    if(out == NULL || ast_ChildLength(out) != 1)
        return out;
    only = ast_ChildRemoveIndex(out, 0);
    ast_Cleanup(out);
    return only;
}

bool whole_number(pcas_ast_t *e, mp_small *n) {
    mp_small den;

    return e != NULL && e->type == NODE_NUMBER && mp_rat_to_ints(e->op.num, n, &den) == MP_OK && den == 1;
}

/*e as a decimal, a NUMBER node. NULL if there's still a letter in it*/
pcas_ast_t *approx_number(pcas_ast_t *e) {
    pcas_ast_t *a = ast_Copy(e);
    int i;

    if(a == NULL)
        return NULL;
    approx(a);
    simplify(a, SIMP_EVAL); /*only numbers left to fold, SIMP_SOLVE would run them through expand for nothing*/
    for(i = 0; i < 8 && a->type != NODE_NUMBER && fold_number_divs(a); i++) /*eval leaves a/b, and then (5/2)(1/sqrt(6)) is two numbers to multiply, a fraction of those another a/b*/
        simplify(a, SIMP_EVAL);
    if(a->type == NODE_NUMBER)
        return a;
    ast_Cleanup(a);
    return NULL;
}

bool approx_double(pcas_ast_t *e, double *v) {
    pcas_ast_t *n = approx_number(e);

    if(n == NULL)
        return false;
    *v = approx_ratio(mp_rat_numer_ref(n->op.num), mp_rat_denom_ref(n->op.num));
    ast_Cleanup(n);
    return true;
}

/*r towards zero, as a long. 0 if imath can't*/
static long whole_part(mp_rat r) {
    mp_int q = mp_int_alloc();
    mp_small v = 0;

    if(q == NULL)
        return 0;
    mp_int_init(q);
    if(mp_int_div(mp_rat_numer_ref(r), mp_rat_denom_ref(r), q, NULL) == MP_OK)
        mp_int_to_int(q, &v);
    mp_int_free(q);
    return (long)v;
}

int solve_in_range(pcas_ast_t **roots, int n, pcas_ast_t *hi) {
    pcas_ast_t *keep[SOLVE_MAX], *val[SOLVE_MAX], *h = approx_number(hi), *sym = ast_MakeSymbol(SYM_N);
    int kept = 0, i, j, k;

    if(h == NULL || sym == NULL || pcas_cancelled) {
        ast_Cleanup(h);
        ast_Cleanup(sym);
        return n;
    }

    for(i = 0; i < n; i++) {
        if(!has_symbol(roots[i], SYM_N)) {
            if(kept < SOLVE_MAX) {
                keep[kept] = roots[i];
                val[kept++] = NULL;
            } else {
                ast_Cleanup(roots[i]);
            }
            continue;
        }
        /*n = 0 and n = 1 give the period, and from that which n's can land in
          range at all (one past each end to be safe). plugging in -4..4 and
          simplifying the lot was 5 ms on the PC, half a minute on the calculator*/
        {
            pcas_ast_t *c0 = solve_at_n(roots[i], sym, 0), *c1 = solve_at_n(roots[i], sym, 1);
            pcas_ast_t *v0 = c0 != NULL ? approx_number(c0) : NULL, *v1 = c1 != NULL ? approx_number(c1) : NULL;
            long lo = -4, up = 4; /*if theres no period to go on, the old spread*/

            if(v0 != NULL && v1 != NULL) {
                mp_rat p = num_FromInt(0), t = num_FromInt(0);

                if(p != NULL && t != NULL) {
                    mp_rat_sub(v1->op.num, v0->op.num, p);
                    if(mp_rat_compare_zero(p) > 0) {
                        mp_rat_neg(v0->op.num, t);
                        mp_rat_div(t, p, t);
                        lo = whole_part(t) - 1;
                        mp_rat_sub(h->op.num, v0->op.num, t);
                        mp_rat_div(t, p, t);
                        up = whole_part(t) + 1;
                        if(up - lo > 16) /*sin(100x), no*/
                            up = lo + 16;
                    }
                }
                num_Cleanup(p);
                num_Cleanup(t);
            }

            for(k = (int)lo; k <= up && !pcas_cancelled; k++) {
                pcas_ast_t *c, *a;
                bool in = false, dup = false;

                if(k == 0 && c0 != NULL) {
                    c = c0;
                    a = v0;
                    c0 = NULL;
                    v0 = NULL;
                } else if(k == 1 && c1 != NULL) {
                    c = c1;
                    a = v1;
                    c1 = NULL;
                    v1 = NULL;
                } else {
                    c = solve_at_n(roots[i], sym, k);
                    a = c != NULL ? approx_number(c) : NULL;
                }
                if(a != NULL)
                    in = mp_rat_compare_zero(a->op.num) >= 0 && mp_rat_compare(a->op.num, h->op.num) < 0;
                /*sin(x) = 1 gives pi/2 from both families, keep one*/
                for(j = 0; in && j < kept; j++)
                    if(val[j] != NULL && mp_rat_compare(val[j]->op.num, a->op.num) == 0)
                        dup = true;
                if(in && !dup && kept < SOLVE_MAX) {
                    simplify(c, SIMP_ALL); /*the full one only for the keepers, pi/4 + pi/2 wants to be 3pi/4*/
                    keep[kept] = c;
                    val[kept++] = a;
                } else {
                    ast_Cleanup(c);
                    ast_Cleanup(a);
                }
            }
            ast_Cleanup(c0);
            ast_Cleanup(c1);
            ast_Cleanup(v0);
            ast_Cleanup(v1);
        }
        ast_Cleanup(roots[i]);
    }

    /*smallest first, by the decimal. the ones without a value (no n in them) stay put*/
    for(i = 1; i < kept; i++) {
        pcas_ast_t *r = keep[i], *rv = val[i];

        for(j = i; j > 0 && rv != NULL && val[j - 1] != NULL && mp_rat_compare(val[j - 1]->op.num, rv->op.num) > 0; j--) {
            keep[j] = keep[j - 1];
            val[j] = val[j - 1];
        }
        keep[j] = r;
        val[j] = rv;
    }
    for(i = 0; i < kept; i++) {
        roots[i] = keep[i];
        ast_Cleanup(val[i]);
    }
    for(i = kept; i < n; i++)
        roots[i] = NULL;
    ast_Cleanup(h);
    ast_Cleanup(sym);
    return kept;
}

/*smallest first, by the decimal. letters stay where they are*/
void sort_roots(pcas_ast_t **out, int n) {
    pcas_ast_t *val[SOLVE_MAX];
    int i, j;

    /*by the decimal, so 1/2 and sqrt(2) sort too. letters stay where they are*/
    for(i = 0; i < n; i++)
        val[i] = approx_number(out[i]);
    for(i = 1; i < n; i++) {
        pcas_ast_t *r = out[i], *rv = val[i];

        for(j = i; j > 0 && rv != NULL && val[j - 1] != NULL
                   && mp_rat_compare(val[j - 1]->op.num, rv->op.num) > 0; j--) {
            out[j] = out[j - 1];
            val[j] = val[j - 1];
        }
        out[j] = r;
        val[j] = rv;
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(val[i]);
}

int solve(pcas_ast_t *expr, Symbol var, pcas_ast_t **out) {
    return solve_ex(expr, var, out, false);
}

/*c abs(u) - c abs(v), two terms with opposite numbers on abs: squaring gives the same roots, none to check out*/
static bool abs_equals_abs(pcas_ast_t *e) {
    pcas_ast_t *t;
    double c[2], v;
    int i = 0;

    if(!isoptype(e, OP_ADD) || ast_ChildLength(e) != 2)
        return false;
    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next, i++) {
        c[i] = 1;
        if(isoptype(t, OP_MULT) && ast_ChildLength(t) == 2 && approx_double(ast_ChildGet(t, 0), &v) && isoptype(ast_ChildGet(t, 1), OP_ABS)) {
            c[i] = v;
        } else if(!isoptype(t, OP_ABS)) {
            return false;
        }
    }
    return c[0] == -c[1];
}

/*Fluxion: abs(u) with var in it and more var around, abs(x) = 2x + 3 or abs(x - 1) = abs(x + 2). c abs(u) + rest = 0 squared is c^2 u^2 = rest^2,
which also has the roots of c abs(u) = -rest the other way round, so the ones that dont work in expr go. two abs terms square one off at a time*/
static int solve_abs(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *t, *f, *term = NULL, *ab = NULL, *sq;
    int n, seen = 0;

    if(!isoptype(e, OP_ADD))
        return SOLVE_UNKNOWN;
    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next) {
        pcas_ast_t *a = isoptype(t, OP_ABS) ? t : NULL;

        if(isoptype(t, OP_MULT))
            for(f = ast_ChildGet(t, 0); f != NULL; f = f->next)
                if(isoptype(f, OP_ABS))
                    a = f;
        if(a != NULL && has_symbol(a, var)) {
            if(++seen > 2)
                return SOLVE_UNKNOWN;
            if(term == NULL) {
                term = t;
                ab = a;
            }
        }
    }
    if(term == NULL)
        return SOLVE_UNKNOWN;

    sq = ast_MakeBinary(OP_ADD,
            ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, term == ab ? ast_MakeInt(1) : rest_of(term, ab, OP_MULT), ast_MakeInt(2)),
                           ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(ab, 0)), ast_MakeInt(2))),
            ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, rest_of(e, term, OP_ADD), ast_MakeInt(2))));
    if(sq == NULL)
        return SOLVE_UNKNOWN;
    n = solve_ex(sq, var, out, complex);
    ast_Cleanup(sq);

    if(n == SOLVE_ALL) /*squared up, abs(x) + x = 0 is x^2 = x^2 and only holds below 0*/
        return SOLVE_UNKNOWN;
    if(abs_equals_abs(e))
        return n;
    return solve_keep_checked(expr, var, out, n, false);
}

/* csc(x), sec(x) or a positive power of one */
static bool never_zero(pcas_ast_t *c) {
    if(isoptype(c, OP_POW)) {
        pcas_ast_t *p = ast_ChildGet(c, 1);

        if(p->type != NODE_NUMBER || mp_rat_compare_zero(p->op.num) <= 0)
            return false;
        c = ast_ChildGet(c, 0);
    }
    return isoptype(c, OP_CSC) || isoptype(c, OP_SEC);
}

/*Fluxion: 2x e^(2x) + e^(2x) factors, each factor with the letter in it solved on its own. unknown when one gives up*/
static int solve_product(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *f = ast_Copy(e), *c, *part[SOLVE_MAX];
    int n = 0, np, i, pieces = 0;

    if(f == NULL)
        return SOLVE_UNKNOWN;
    factor(f, FAC_ALL);
    if(!isoptype(f, OP_MULT)) {
        ast_Cleanup(f);
        return SOLVE_UNKNOWN;
    }
    for(c = ast_ChildGet(f, 0); c != NULL; c = c->next)
        pieces += has_symbol(c, var);
    if(pieces < 2) {
        ast_Cleanup(f);
        return SOLVE_UNKNOWN;
    }
    for(c = ast_ChildGet(f, 0); c != NULL && n >= 0 && !pcas_cancelled; c = c->next) {
        if(!has_symbol(c, var))
            continue;
        if(never_zero(c))
            continue;
        for(i = 0; i < SOLVE_MAX; i++)
            part[i] = NULL;
        np = solve_ex(c, var, part, complex);
        if(np < 0 || n + np > SOLVE_MAX)
            n = SOLVE_UNKNOWN;
        for(i = 0; i < np && n >= 0; i++)
            out[n++] = part[i];
        for(; i < np; i++)
            ast_Cleanup(part[i]);
    }
    ast_Cleanup(f);
    if(n < 0)
        solve_clear_roots(out);
    return n;
}

/*Fluxion: var under a fraction bar, (3x-y)/(x+y) = 5/8. clear_denominators only takes numbers off,
so it goes over one denominator here and the top gets solved. a root that makes a bottom 0
was never a root (x/x = 0 has none), cancelled ones too ((x^2-1)/(x-1) = 2 ends up x = 1)*/
static int solve_over(pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *c = ast_Copy(expr);
    int n = SOLVE_UNKNOWN, i, k;

    if(c == NULL)
        return SOLVE_UNKNOWN;
    simplify(c, SIMP_SOLVE);
    comdenom(c, false);
    fold_number_divs(c); /*-3/2 is a number too*/
    if(isoptype(c, OP_MULT) && ast_ChildLength(c) == 2 && ast_ChildGet(c, 0)->type == NODE_NUMBER && !solve_is_zero(ast_ChildGet(c, 0))
       && isoptype(ast_ChildGet(c, 1), OP_DIV)) { /*1/2 x/(x+1) = 0 is x/(x+1) = 0*/
        pcas_ast_t *frac = ast_Copy(ast_ChildGet(c, 1));

        if(frac != NULL) {
            ast_Cleanup(c);
            c = frac;
        }
    }
    if(!pcas_cancelled && !has_symbol(c, var)) {
        /*nothing with var left, x/(x-1) = 1/(x-1) ends up 1 = 0. the x = 1 that made it cancel is out anyway*/
        n = solve_is_zero(c) ? SOLVE_ALL : c->type == NODE_NUMBER ? 0 : SOLVE_UNKNOWN;
        ast_Cleanup(c);
        return n;
    }
    if(pcas_cancelled || !bottom_zero(expr, var, NULL)) {
        ast_Cleanup(c);
        return SOLVE_UNKNOWN;
    }
    if(isoptype(c, OP_DIV) && has_symbol(ast_ChildGet(c, 1), var))
        n = solve_ex(ast_ChildGet(c, 0), var, out, complex);
    else if(!bottom_zero(c, var, NULL)) /*it all cancelled, what's left has no fraction in it*/
        n = solve_ex(c, var, out, complex);

    for(i = k = 0; n > 0 && i < n; i++) {
        if(bottom_zero(expr, var, out[i]))
            ast_Cleanup(out[i]);
        else
            out[k++] = out[i];
    }
    if(n > 0) {
        for(i = k; i < n; i++)
            out[i] = NULL;
        n = k;
    }
    ast_Cleanup(c);
    return n;
}

/*Fluxion: a polynomial in one sin / cos / tan / exponential, 2sin(x)^2 - sin(x) - 1 = 0 or e^(2x) - 3e^x + 2 = 0. solved for a letter u first, then each u = atom for var*/
static int solve_atom(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex) {
    static int depth = 0; /*u = sin(x^2 + x) would come straight back here*/
    pcas_ast_t *a = solve_atom_of(e, var), *g, *c, *us[SOLVE_MAX] = {NULL};
    Symbol u;
    int nu, n = 0, i, j;

    if(a == NULL || depth > 0)
        return SOLVE_UNKNOWN;
    if(isoptype(a, OP_POW))
        a = solve_smaller_base(e, var, a);
    g = ast_Copy(a);
    c = ast_Copy(e);
    if(g == NULL || c == NULL) {
        ast_Cleanup(g);
        ast_Cleanup(c);
        return SOLVE_UNKNOWN;
    }
    if(isoptype(g, OP_POW)) /*e^(2x) as e^x, the powers get measured in it*/
        replace_node(ast_ChildGet(g, 1), ast_MakeSymbol(var));
    for(u = SYM_Z; u > SYM_A && (u == var || has_symbol(e, u)); u--)
        ;
    if(!solve_swap_atom(c, g, var, u) || has_symbol(c, var)) {
        ast_Cleanup(g);
        ast_Cleanup(c);
        return SOLVE_UNKNOWN;
    }
    depth++;
    nu = solve_ex(c, u, us, false);
    ast_Cleanup(c);
    if(nu < 0)
        n = SOLVE_UNKNOWN;
    for(i = 0; i < nu && n >= 0 && !pcas_cancelled; i++) {
        pcas_ast_t *eq, *part[SOLVE_MAX] = {NULL};
        int np;

        if(isoptype(g, OP_POW) && is_negative_for_sure(us[i])) /*e^x = -2 has no real x*/
            continue;
        eq = ast_MakeBinary(OP_ADD, ast_Copy(g), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(us[i])));
        np = eq != NULL ? solve_ex(eq, var, part, complex) : SOLVE_UNKNOWN;

        ast_Cleanup(eq);
        if(np < 0 || n + np > SOLVE_MAX)
            n = SOLVE_UNKNOWN;
        for(j = 0; j < np && n >= 0; j++)
            out[n++] = part[j];
        for(; j < np; j++)
            ast_Cleanup(part[j]);
    }
    depth--;
    for(i = 0; i < nu; i++)
        ast_Cleanup(us[i]);
    ast_Cleanup(g);
    if(n < 0)
        solve_clear_roots(out);
    return n;
}

/*Fluxion: a root twice is once. sin(x) = 1 gives pi/2 + 2pi n and 2pi n + pi/2*/
static int drop_repeats(pcas_ast_t **out, int n) {
    int i, j, k;

    for(i = 1; i < n; i++) {
        pcas_ast_t *a = ast_Copy(out[i]);
        bool same = false;

        if(a == NULL)
            break;
        simplify_canonical_form(a, CANONICAL_ALL);
        for(j = 0; j < i && !same; j++) {
            pcas_ast_t *b = ast_Copy(out[j]);

            if(b == NULL)
                break;
            simplify_canonical_form(b, CANONICAL_ALL);
            same = ast_Compare(a, b);
            ast_Cleanup(b);
        }
        ast_Cleanup(a);
        if(same) {
            ast_Cleanup(out[i]);
            for(k = i; k < n - 1; k++)
                out[k] = out[k + 1];
            out[--n] = NULL;
            i--;
        }
    }
    return n;
}

static bool has_family(pcas_ast_t **out, int n) {
    int i;

    for(i = 0; i < n; i++)
        if(has_symbol(out[i], SYM_N))
            return true;
    return false;
}

/*the whole equation worked out with every identity is 0 = 0, or it's 0 at a few places a float can tell (sin(3x) = 3sin(x) - 4sin(x)^3, not one a table has)*/
static bool solve_all_by_identity(pcas_ast_t *expr, Symbol var) {
    static const double at[6] = { 0.37, 1.3, 2.1, 0.9, -0.8, -1.5 };
    pcas_ast_t *c = ast_Copy(expr), *x = ast_MakeSymbol(var);
    double v;
    int i, seen = 0;
    bool zero = false;

    if(c == NULL || x == NULL) {
        ast_Cleanup(c);
        ast_Cleanup(x);
        return false;
    }
    simplify(c, SIMP_ALL);
    zero = !pcas_cancelled && solve_is_zero(c);
    ast_Cleanup(c);
    for(i = 0; !zero && i < 6 && !pcas_cancelled; i++) {
        if(!number_at(expr, x, at[i], &v))
            continue;
        if(fabs(v) > 1e-4 * (1 + fabs(at[i])))
            break;
        seen++;
    }
    zero = zero || (i == 6 && seen >= 3);
    ast_Cleanup(x);
    return zero;
}

int solve_ex(pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *e = ast_Copy(expr);
    coefs_t p;
    int n = SOLVE_UNKNOWN;

    if(e == NULL) /*Fluxion: oom*/
        return SOLVE_UNKNOWN;

    simplify(e, SIMP_SOLVE);
    expand(e, EXP_ALL);
    simplify(e, SIMP_SOLVE);
    solve_clear_denominators(&e);
    if(pcas_cancelled) { /*half expanded, don't read it as a polynomial*/
        ast_Cleanup(e);
        return SOLVE_UNKNOWN;
    }

    if(solve_read_poly(e, var, &p)) {
        if(p.deg == 0) {
            if(solve_is_zero(p.c[0]))
                n = SOLVE_ALL;
            else if(p.c[0]->type == NODE_NUMBER)
                n = 0;
        } else if(p.deg == 1) {
            out[0] = solve_linear_root(&p);
            n = 1;
        } else if(p.numeric && p.deg <= SOLVE_MAX) {
            pcas_ast_t *f = ast_Copy(e); /*e stays whole for isolate, x^5-1 is one x and (x-1)(x^4+..) is five*/

            if(f != NULL)
                factor(f, FAC_POLYNOMIAL);
            n = solve_solve_factor(f, var, out, 0, complex);
            ast_Cleanup(f);
        } else if(p.deg == 2) {
            n = solve_solve_quadratic_sym(&p, out, 0);   /*letters in the coefs, no factoring those*/
        } else if(p.deg == 4) {
            n = solve_solve_factor(e, var, out, 0, complex);   /*x^4 + a x^2 + b, only the even ones come out*/
        }
        solve_coefs_free(&p);
    }

    if(n == SOLVE_UNKNOWN)
        solve_clear_roots(out); /*roots solve_factor had before it gave up, the next tries write from 0*/
    if(n == SOLVE_UNKNOWN && !pcas_cancelled)
        n = solve_solve_sin_cos(e, var, out, complex);
    if(n == SOLVE_UNKNOWN)
        solve_clear_roots(out);
    if(n == SOLVE_UNKNOWN && !pcas_cancelled && count_var(e, var) == 1) {
        n = solve_isolate(e, var, out, complex);   /*not a polynomial in it, but it's only there once*/
        n = solve_drop_undefined(out, n);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled && solve_read_poly(e, var, &p)) { /*x^3 - 3a x^2 + 3a^2 x - a^3 is (x - a)^3, no formula for those with letters*/
        pcas_ast_t *f = p.deg == 3 || p.deg == 4 ? ast_Copy(e) : NULL;

        solve_coefs_free(&p);
        if(f != NULL) {
            solve_clear_roots(out);
            factor(f, FAC_POLYNOMIAL);
            n = solve_solve_factor(f, var, out, 0, complex);
            ast_Cleanup(f);
        }
    }

    if(n == SOLVE_UNKNOWN && !pcas_cancelled)
        n = solve_over(expr, var, out, complex);
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion: before solve_root_away, it expands on sqrt(x) + x^(1/4) = 2*/
        solve_clear_roots(out);
        n = solve_solve_fraction_powers(e, expr, var, out);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_solve_root_away(e, expr, var, out, complex);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_abs(e, expr, var, out, complex);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_solve_logs(e, expr, var, out, complex);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) {
        solve_clear_roots(out);
        n = solve_log_base(e, expr, var, out);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_solve_exp_bases(e, expr, var, out, complex);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_atom(e, var, out, complex);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_product(e, var, out, complex);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_solve_trig_ratio(e, var, out, complex);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_solve_double_angle(e, var, out, complex);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled) { /*Fluxion*/
        solve_clear_roots(out);
        n = solve_solve_trig_tan(e, expr, var, out);
    }
    if(n > 0 && !pcas_cancelled && solve_has_root_of(expr, var)) { /*Fluxion: sqrt(-x) = -2 got x = -4 off simplify's i sqrt(x)*/
        int i, k;

        for(i = k = 0; i < n; i++) {
            if(!has_imaginary_node(out[i]) && solve_checks_out(expr, var, out[i], false) == 0)
                ast_Cleanup(out[i]);
            else
                out[k++] = out[i];
        }
        for(i = k; i < n; i++)
            out[i] = NULL;
        n = k;
    }

    if(!pcas_cancelled && ((n > 0 && has_family(out, n)) || n == SOLVE_UNKNOWN) && solve_all_by_identity(expr, var)) { /*sin(x)^2 + cos(x)^2 = 1 gave 2n pi + pi from its substitution*/
        solve_clear_roots(out);
        n = SOLVE_ALL;
    }

    if(pcas_cancelled) /*half a root list isn't an answer either*/
        n = SOLVE_UNKNOWN;

    if(n == SOLVE_UNKNOWN)
        solve_clear_roots(out); /*roots found before giving up aren't all of them*/
    else if(n > 0) {
        sort_roots(out, n);
        n = drop_repeats(out, n);
    }

    ast_Cleanup(e);
    return n;
}
