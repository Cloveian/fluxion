#include "shared.h"

/*-c[0] / c[1]*/
pcas_ast_t *solve_linear_root(coefs_t *p) {
    pcas_ast_t *r;

    if(solve_is_zero(p->c[0]))
        return ast_MakeInt(0);

    r = ast_MakeBinary(OP_DIV,
            ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(p->c[0])),
            ast_Copy(p->c[1]));
    simplify(r, SIMP_SOLVE);
    return r;
}

/*mid + sign*sqrt(q). as -b/2a +- sqrt(d/4a^2) rather than (-b +- sqrt(d))/2a: the
2a cancels inside the root, so X^2=2 gives sqrt(2), not sqrt(8)/2 (the engine
doesn't take square factors out of roots)*/
/*q < 0 goes in as i*sqrt(-q), so it comes out with an i and not as sqrt(-3)*/
/*>w<*/
pcas_ast_t *solve_quadratic_root(mp_rat mid, mp_rat q, int sign) {
    pcas_ast_t *r = ast_MakeOperator(OP_ADD), *s, *qn;

    ast_ChildAppend(r, ast_MakeNumber(num_Copy(mid)));
    if(sign != 0) {
        qn = ast_MakeNumber(num_Copy(q));
        if(qn != NULL && mp_rat_compare_zero(q) < 0) /*Fluxion: before the pow, an oom there frees qn*/
            mp_rat_neg(qn->op.num, qn->op.num);
        s = ast_MakeBinary(OP_POW, qn, ast_MakeNumber(num_FromFraction(1, 2)));
        if(mp_rat_compare_zero(q) < 0)
            s = ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_IMAG), s);
        ast_ChildAppend(r, ast_MakeBinary(OP_MULT, ast_MakeInt(sign), s));
    }
    simplify(r, SIMP_SOLVE);
    return r;
}

/*out[n] = r, unless r never got made (oom). the sweep found sort_roots tripping on
a NULL in the middle of the list*/
int solve_add_root(pcas_ast_t **out, int n, pcas_ast_t *r) {
    if(r != NULL)
        out[n++] = r;
    return n;
}

/*roots of a*X^2 + b*X + c, all numbers, added at out[n]. the complex ones only if
complex. returns the new count.*/
int solve_solve_quadratic(coefs_t *p, pcas_ast_t **out, int n, bool complex) {
    mp_rat a, b, c, mid, q, t;

    /*if read_poly got cut short (cancel, oom) the coefs are still sums, and
    op.num off an operator node is a garbage pointer. the sweep found that one*/
    if(pcas_cancelled)
        return SOLVE_UNKNOWN;
    a = num_Copy(p->c[2]->op.num);
    b = solve_is_zero(p->c[1]) ? num_FromInt(0) : num_Copy(p->c[1]->op.num);
    c = solve_is_zero(p->c[0]) ? num_FromInt(0) : num_Copy(p->c[0]->op.num);
    mid = num_FromInt(0);
    q = num_FromInt(0);
    t = num_FromInt(0);
    if(a == NULL || b == NULL || c == NULL || mid == NULL || q == NULL || t == NULL) { /*oom*/
        num_Cleanup(a);
        num_Cleanup(b);
        num_Cleanup(c);
        num_Cleanup(mid);
        num_Cleanup(q);
        num_Cleanup(t);
        return SOLVE_UNKNOWN;
    }

    /*mid = -b/2a, q = mid^2 - c/a (= (b^2 - 4ac)/4a^2)*/
    mp_rat_set_value(t, -2, 1);
    mp_rat_div(b, a, mid);
    mp_rat_div(mid, t, mid);
    mp_rat_mul(mid, mid, q);
    mp_rat_div(c, a, t);
    mp_rat_sub(q, t, q);

    if(mp_rat_compare_zero(q) == 0) {
        n = solve_add_root(out, n, solve_quadratic_root(mid, q, 0));
    } else if(mp_rat_compare_zero(q) > 0 || complex) {
        /*smallest first. complex ones have no decimal so sort_roots leaves them, -i first*/
        n = solve_add_root(out, n, solve_quadratic_root(mid, q, -1));
        n = solve_add_root(out, n, solve_quadratic_root(mid, q, 1));
    }

    num_Cleanup(a);
    num_Cleanup(b);
    num_Cleanup(c);
    num_Cleanup(mid);
    num_Cleanup(q);
    num_Cleanup(t);
    return n;
}

/*sqrt(d) with any square number factor pulled out front, sqrt(4(y_3)) as
2sqrt(y_3). left to simplify the 4 just gets distributed back in and it stays a
lump. only the number child of a product, a plain number sqrt works already*/
static pcas_ast_t *root_of(pcas_ast_t *d, long *k) {
    pcas_ast_t *num = NULL;
    mp_small n, den;
    long s;
    unsigned i;

    *k = 1;
    if(d == NULL) /*Fluxion: oom in the copy*/
        return NULL;
    if(isoptype(d, OP_MULT))
        for(i = 0; i < ast_ChildLength(d) && num == NULL; i++)
            if(ast_ChildGet(d, i)->type == NODE_NUMBER)
                num = ast_ChildGet(d, i);
    if(num == NULL || mp_rat_to_ints(num->op.num, &n, &den) != MP_OK || den != 1 || n < 4)
        return ast_MakeBinary(OP_POW, d, ast_MakeNumber(num_FromFraction(1, 2)));

    for(s = 1; (s + 1) * (s + 1) <= n; s++)
        ;
    for(*k = s; *k > 1 && n % (*k * *k) != 0; (*k)--)
        ;
    if(*k > 1)
        mp_rat_set_value(num->op.num, n / (*k * *k), 1);
    return ast_MakeBinary(OP_POW, d, ast_MakeNumber(num_FromFraction(1, 2)));
}

/*nodes in e*/
static int size_of(pcas_ast_t *e) {
    pcas_ast_t *c;
    int n = 1;

    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            n += size_of(c);
    return n;
}

/*e multiplied out, and as a sum of its terms over the number, when that has fewer nodes. (2a + 2sqrt(b))/2 is a + sqrt(b), 2b/2 is b*/
static void smaller(pcas_ast_t *e) {
    pcas_ast_t *t = ast_Copy(e), *c, *sum;

    if(t == NULL)
        return;
    expand(t, EXP_ALL);
    simplify(t, SIMP_SOLVE);
    if(pcas_cancelled) { /*half done*/
        ast_Cleanup(t);
        return;
    }
    if(isoptype(t, OP_DIV) && ast_ChildGet(t, 1)->type == NODE_NUMBER && isoptype(ast_ChildGet(t, 0), OP_ADD)) { /*over a number only, a letter in the bottom stays*/
        sum = ast_MakeOperator(OP_ADD);
        for(c = ast_ChildGet(ast_ChildGet(t, 0), 0); c != NULL && sum != NULL; c = c->next)
            ast_ChildAppend(sum, ast_MakeBinary(OP_DIV, ast_Copy(c), ast_Copy(ast_ChildGet(t, 1))));
        if(sum != NULL) {
            simplify(sum, SIMP_SOLVE);
            if(size_of(sum) < size_of(t)) {
                ast_Cleanup(t);
                t = sum;
            } else {
                ast_Cleanup(sum);
            }
        }
    }
    if(size_of(t) < size_of(e))
        replace_node(e, t);
    else
        ast_Cleanup(t);
}

/*q as a perfect square, w^2 or 9a^2 (the factored forms), its root new: w, 3a, i b for -b^2. NULL when it isn't one, a root of that sign would be abs(w)*/
static pcas_ast_t *perfect_root(pcas_ast_t *q) {
    pcas_ast_t *f = ast_Copy(q), *c, *r = NULL, *k;
    mp_small n, den, s;
    bool imag = false;

    if(f == NULL)
        return NULL;
    factor(f, FAC_ALL);
    if(pcas_cancelled) {
        ast_Cleanup(f);
        return NULL;
    }
    if(isoptype(f, OP_POW) && is_ast_int(ast_ChildGet(f, 1), 2)) {
        r = ast_Copy(ast_ChildGet(f, 0));
    } else if(isoptype(f, OP_MULT)) {
        r = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(f, 0); c != NULL && r != NULL; c = c->next) {
            if(c->type == NODE_NUMBER && mp_rat_to_ints(c->op.num, &n, &den) == MP_OK && den == 1 && n != 0) {
                if(n < 0) { /*-b^2 is (i b)^2*/
                    n = -n;
                    imag = !imag;
                }
                for(s = 1; s * s < n; s++)
                    ;
                if(s * s != n || (k = ast_MakeInt((int)s)) == NULL)
                    break;
                ast_ChildAppend(r, k);
            } else if(isoptype(c, OP_POW) && is_ast_int(ast_ChildGet(c, 1), 2)) {
                ast_ChildAppend(r, ast_Copy(ast_ChildGet(c, 0)));
            } else {
                break;
            }
        }
        if(c != NULL) {
            ast_Cleanup(r);
            r = NULL;
        } else if(imag) {
            ast_ChildAppend(r, ast_MakeSymbol(SYM_IMAG));
        }
    }
    ast_Cleanup(f);
    return r;
}

/*a x^2 + b x + c with a b c being expressions in other letters, y = x^2 + 3 solved
for x. the plain formula built as a tree, (-b +- sqrt(b^2 - 4ac)) / 2a, and
simplify sorts it out. the discriminant gets factored first so sqrt(4y_12) comes
out as 2sqrt(y_3) and not a lump*/
int solve_solve_quadratic_sym(coefs_t *p, pcas_ast_t **out, int n) {
    int sign, k;
    long a, b, g = 1, rk;
    pcas_ast_t *disc, *root;
    bool double_root;

    /*a negative in front only ever gives /-2 or /(-pi), so flip the lot*/
    if(p->c[2] != NULL && is_negative_for_sure(p->c[2]))
        for(k = 0; k < 3; k++)
            if(p->c[k] != NULL) {
                p->c[k] = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), p->c[k]);
                simplify(p->c[k], SIMP_SOLVE);
            }

    disc = ast_MakeBinary(OP_ADD,
        ast_MakeBinary(OP_POW, solve_coef(p, 1), ast_MakeInt(2)),
        ast_MakeBinary(OP_MULT, ast_MakeInt(-4), ast_MakeBinary(OP_MULT, solve_coef(p, 2), solve_coef(p, 0))));
    expand(disc, EXP_ALL); /*(-a - b)^2 - 4ab is (a - b)^2 once it's multiplied out*/
    simplify(disc, SIMP_SOLVE);
    factor(disc, FAC_ALL);
    if(disc == NULL || pcas_cancelled) { /*Fluxion: oom*/
        ast_Cleanup(disc);
        return SOLVE_UNKNOWN;
    }
    double_root = is_ast_int(disc, 0);  /*(x_sqrt2)^2, say it once*/

    /*a y^2 + c = 0 with a 1 or -1 is +-sqrt(-c/a), x^2 + y^2 = 1 gives +-sqrt(1 - x^2) and not sqrt((x+1)(-4x+4))/2. other a read better as the formula*/
    if(!double_root && p->c[0] != NULL && (p->c[1] == NULL || solve_is_zero(p->c[1])) && p->c[2] != NULL && (is_ast_int(p->c[2], 1) || is_ast_int(p->c[2], -1))) {
        pcas_ast_t *q = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), solve_coef(p, 0)), solve_coef(p, 2)), *r, *square;

        simplify(q, SIMP_SOLVE);
        square = perfect_root(q);
        for(sign = -1; sign <= 1 && !pcas_cancelled; sign += 2) {
            r = ast_MakeBinary(OP_MULT, ast_MakeInt(sign), square != NULL ? ast_Copy(square) : ast_MakeBinary(OP_POW, ast_Copy(q), ast_MakeNumber(num_FromFraction(1, 2))));
            simplify(r, SIMP_SOLVE);
            n = solve_add_root(out, n, r);
        }
        ast_Cleanup(q);
        ast_Cleanup(square);
        ast_Cleanup(disc);
        return n;
    }

    root = root_of(ast_Copy(disc), &rk);
    if(root != NULL) { /*sqrt(a^2) is abs(a) and both signs are roots anyway, x^2 + a x is 0 and -a*/
        pcas_ast_t *u = ast_Copy(root);

        if(u != NULL)
            simplify(u, SIMP_SOLVE);
        if(u == NULL || pcas_cancelled) { /*oom, the tree is half done*/
            ast_Cleanup(u);
            ast_Cleanup(root);
            ast_Cleanup(disc);
            return SOLVE_UNKNOWN;
        }
        if(isoptype(u, OP_ABS) || (isoptype(u, OP_POW) && isoptype(ast_ChildGet(u, 0), OP_POW) && is_ast_int(ast_ChildGet(ast_ChildGet(u, 0), 1), 2))) {
            ast_Cleanup(root);
            root = ast_Copy(ast_ChildGet(isoptype(u, OP_ABS) ? u : ast_ChildGet(u, 0), 0));
        }
        ast_Cleanup(u);
    }

    for(sign = double_root ? 1 : -1; sign <= 1 && !pcas_cancelled; sign += 2) {
        pcas_ast_t *r;

        /*(-4 +- 2sqrt(..))/4 with a and b numbers, simplify won't cancel the 2
        on its own, so take the gcd out here. c can be whatever*/
        if(solve_coef_small(p, 2, &a) && solve_coef_small(p, 1, &b))
            g = gcd_small(gcd_small(b, rk), 2 * a);
        if(g < 1)
            g = 1;
        r = ast_MakeBinary(OP_DIV,
            ast_MakeBinary(OP_ADD,
                ast_MakeBinary(OP_MULT, ast_MakeInt(-1), g > 1 ? ast_MakeInt((int)(b / g)) : solve_coef(p, 1)),
                ast_MakeBinary(OP_MULT, ast_MakeInt(sign * (int)(rk / g)), ast_Copy(root))),
            g > 1 ? ast_MakeInt((int)(2 * a / g)) : ast_MakeBinary(OP_MULT, ast_MakeInt(2), solve_coef(p, 2)));
        simplify(r, SIMP_SOLVE);
        smaller(r);
        n = solve_add_root(out, n, r);
    }
    ast_Cleanup(root);
    ast_Cleanup(disc);
    return n;
}

/*a*b into *out, false if it doesnt fit a long (24 bit int on the calculator, long is 32)*/
bool solve_mul_small(mp_small a, mp_small b, mp_small *out) {
    mp_small x = a < 0 ? -a : a;

    if(x != 0 && (b > MP_SMALL_MAX / x || b < -(MP_SMALL_MAX / x)))
        return false;
    *out = a * b;
    return true;
}

/*the kth powers in *m taken out, f up to 1000, k 2 or 3. 54 and 3 leaves 2, gives 3.
only small factors get tried, the calculator has to do this too*/
mp_small solve_take_powers(mp_small *m, int k) {
    mp_small f, fk, front = 1;

    for(f = 2; f <= 1000; f++) {
        fk = k == 2 ? f * f : f * f * f;
        if(fk > *m)
            break;
        while(*m % fk == 0) {
            *m /= fk;
            front *= f;
        }
    }
    return front;
}

/*splits r^(1/k) into front * m^(1/k) / d with all three whole, r > 0. false on overflow*/
bool solve_root_parts(mp_rat r, int k, mp_small *front, mp_small *m, mp_small *d) {
    mp_small n;
    int i;

    if(mp_rat_to_ints(r, &n, d) != MP_OK || n <= 0)
        return false;
    for(*m = n, i = 1; i < k; i++)
        if(!solve_mul_small(*m, *d, m))
            return false;
    *front = solve_take_powers(m, k);
    return true;
}

/*r^(1/k), r >= 0, k 2 or 3, as the root of n*d^(k-1) over d so the bottom is
whole, with the kth powers taken out front: sqrt(31/108) is sqrt(93)/18, cbrt(16)
is 2cbrt(2). simplify leaves those alone. a plain number if it comes out even*/
pcas_ast_t *solve_root_rat(mp_rat r, int k) {
    mp_small front, m, d;

    if(mp_rat_compare_zero(r) == 0)
        return ast_MakeInt(0);
    if(!solve_root_parts(r, k, &front, &m, &d)) /*too big to bother*/
        return ast_MakeBinary(OP_POW, ast_MakeNumber(num_Copy(r)), ast_MakeNumber(num_FromFraction(1, k)));
    if(m == 1)
        return ast_MakeNumber(num_FromFraction(front, d));
    return ast_MakeBinary(OP_DIV,
        ast_MakeBinary(OP_MULT, ast_MakeInt(front), ast_MakeBinary(OP_POW, ast_MakeInt(m), ast_MakeNumber(num_FromFraction(1, k)))),
        ast_MakeInt(d));
}
