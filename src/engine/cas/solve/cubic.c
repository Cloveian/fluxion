#include "shared.h"

/*cbrt(mid + sg*sqrt(disc)) as sign*cbrt(|...|), NULL when it's 0. approx gives up
on x^(1/3) of a negative, and then sort_roots can't place it. the sign comes from
mid^2 against disc, no decimals*/
static pcas_ast_t *cardano_term(mp_rat mid, mp_rat disc, int sg) {
    mp_rat t = num_FromInt(0);
    pcas_ast_t *s, *in = NULL, *r;
    mp_small f, m, e, mn, md, d, a, b;
    int sign, cmp;

    if(t == NULL)
        return NULL;
    mp_rat_mul(mid, mid, t);
    cmp = mp_rat_compare(t, disc);
    if(mp_rat_compare_zero(mid) == 0 || mp_rat_compare_zero(mid) == sg || cmp < 0)
        sign = sg;
    else
        sign = cmp == 0 ? 0 : mp_rat_compare_zero(mid);
    if(sign == 0) {
        num_Cleanup(t);
        return NULL;
    }

    s = solve_root_rat(disc, 2);
    if(s == NULL) {
        num_Cleanup(t);
        return NULL;
    }
    if(s->type == NODE_NUMBER) {
        /*disc was a square, so its all one number and the cube root can come out too*/
        if(sg > 0)
            mp_rat_add(mid, s->op.num, t);
        else
            mp_rat_sub(mid, s->op.num, t);
        if(sign < 0)
            mp_rat_neg(t, t);
        ast_Cleanup(s);
        in = solve_root_rat(t, 3);
    } else {
        /*sign*mid + sign*sg*f sqrt(m)/e over one whole bottom d*/
        if(solve_root_parts(disc, 2, &f, &m, &e) && mp_rat_to_ints(mid, &mn, &md) == MP_OK
           && solve_mul_small(md / gcd_small(md, e), e, &d)
           && solve_mul_small(sign * mn, d / md, &a) && solve_mul_small(sign * sg * f, d / e, &b))
            in = solve_cbrt_surd(a, b, m, d);
        if(in != NULL) {
            ast_Cleanup(s);
        } else {
            /*too big for longs, the fraction stays inside then*/
            mp_rat_copy(mid, t);
            if(sign < 0)
                mp_rat_neg(t, t);
            in = ast_MakeBinary(OP_ROOT, ast_MakeInt(3),
                ast_MakeBinary(OP_ADD, ast_MakeNumber(num_Copy(t)), ast_MakeBinary(OP_MULT, ast_MakeInt(sign * sg), s)));
        }
    }
    num_Cleanup(t);
    r = ast_MakeBinary(OP_MULT, ast_MakeInt(sign), in);
    return r;
}

/*(-1 + sg*i*sqrt(3))/2, a cube root of 1*/
static pcas_ast_t *unity(int sg) {
    return ast_MakeBinary(OP_DIV,
        ast_MakeBinary(OP_ADD, ast_MakeInt(-1),
            ast_MakeBinary(OP_MULT, ast_MakeInt(sg),
                ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_IMAG),
                    ast_MakeBinary(OP_POW, ast_MakeInt(3), ast_MakeNumber(num_FromFraction(1, 2)))))),
        ast_MakeInt(2));
}

/*wu*U + wv*V + shift, either cbrt term can be missing (NULL)*/
static pcas_ast_t *cardano_root(pcas_ast_t *u, pcas_ast_t *v, int wu, int wv, mp_rat shift) {
    pcas_ast_t *r = ast_MakeOperator(OP_ADD);

    if(r == NULL)
        return NULL;
    if(u != NULL)
        ast_ChildAppend(r, wu == 0 ? ast_Copy(u) : ast_MakeBinary(OP_MULT, unity(wu), ast_Copy(u)));
    if(v != NULL)
        ast_ChildAppend(r, wv == 0 ? ast_Copy(v) : ast_MakeBinary(OP_MULT, unity(wv), ast_Copy(v)));
    ast_ChildAppend(r, ast_MakeNumber(num_Copy(shift)));
    simplify(r, SIMP_SOLVE);
    return r;
}

/*true if e is some rational c times pi (pi, n pi, pi/m or n pi/m), which is what a
folded acos comes back as*/
static bool pi_part(pcas_ast_t *e, mp_rat c) {
    pcas_ast_t *top = e, *x, *y;

    if(isoptype(e, OP_DIV)) {
        if(ast_ChildGet(e, 1)->type != NODE_NUMBER || solve_is_zero(ast_ChildGet(e, 1)))
            return false;
        top = ast_ChildGet(e, 0);
    }
    if(top->type == NODE_SYMBOL && top->op.symbol == SYM_PI) {
        mp_rat_set_value(c, 1, 1);
    } else if(isoptype(top, OP_MULT) && ast_ChildLength(top) == 2) {
        x = ast_ChildGet(top, 0);
        y = ast_ChildGet(top, 1);
        if(x->type != NODE_NUMBER) {
            x = y;
            y = ast_ChildGet(top, 0);
        }
        if(x->type != NODE_NUMBER || y->type != NODE_SYMBOL || y->op.symbol != SYM_PI)
            return false;
        mp_rat_copy(x->op.num, c);
    } else {
        return false;
    }
    if(top != e)
        mp_rat_div(c, ast_ChildGet(e, 1)->op.num, c);
    return true;
}

/*a*X^3 + b*X^2 + c*X + d, all numbers, added at out[n]. X = t - b/3a gives
t^3 + pt + q, and the sign of disc = (q/2)^2 + (p/3)^3 says which way:
below 0 three real roots, the cos one (cardano would want cube roots of complex
numbers for those). above 0 one real root by cardano, unknown if complex. 0 is
a repeated root, factor() misses those in a cubic in x^2 ((x^2-2)^3 from
solve_even). returns the new count*/
static int solve_cubic(coefs_t *p, pcas_ast_t **out, int n, bool complex) {
    mp_rat a, b, c, d, pp, q, disc, mid, shift, t, k;
    int i;

    if(pcas_cancelled)
        return SOLVE_UNKNOWN;
    a = num_FromInt(0);
    b = num_FromInt(0);
    c = num_FromInt(0);
    d = num_FromInt(0);
    pp = num_FromInt(0);
    q = num_FromInt(0);
    disc = num_FromInt(0);
    mid = num_FromInt(0);
    shift = num_FromInt(0);
    t = num_FromInt(0);
    k = num_FromInt(0);
    if(a == NULL || b == NULL || c == NULL || d == NULL || pp == NULL || q == NULL || disc == NULL
       || mid == NULL || shift == NULL || t == NULL || k == NULL
       || !solve_coef_rat(p->lead, a) || !solve_coef_rat(p->c[2], b) || !solve_coef_rat(p->c[1], c) || !solve_coef_rat(p->c[0], d)
       || mp_rat_compare_zero(a) == 0) {
        n = SOLVE_UNKNOWN;
        goto done;
    }

    /*monic first, then p = c - b^2/3, q = 2b^3/27 - bc/3 + d*/
    mp_rat_div(b, a, b);
    mp_rat_div(c, a, c);
    mp_rat_div(d, a, d);
    mp_rat_mul(b, b, t);
    mp_rat_set_value(k, 1, 3);
    mp_rat_mul(t, k, t);
    mp_rat_sub(c, t, pp);
    mp_rat_expt(b, 3, q);
    mp_rat_set_value(k, 2, 27);
    mp_rat_mul(q, k, q);
    mp_rat_mul(b, c, t);
    mp_rat_set_value(k, 1, 3);
    mp_rat_mul(t, k, t);
    mp_rat_sub(q, t, q);
    mp_rat_add(q, d, q);

    /*shift = -b/3, mid = -q/2, disc = (q/2)^2 + (p/3)^3*/
    mp_rat_set_value(k, -1, 3);
    mp_rat_mul(b, k, shift);
    mp_rat_set_value(k, -1, 2);
    mp_rat_mul(q, k, mid);
    mp_rat_mul(mid, mid, disc);
    mp_rat_set_value(k, 1, 3);
    mp_rat_mul(pp, k, t);
    mp_rat_expt(t, 3, t);
    mp_rat_add(disc, t, disc);

    if(mp_rat_compare_zero(disc) < 0) {
        /*2 sqrt(-p/3) cos(acos((3q/2p) sqrt(-3/p))/3 - 2pi k/3), k = 0 1 2. p < 0 here*/
        pcas_ast_t *amp, *arg, *theta;
        mp_rat cpi;
        bool nice, folded;

        mp_rat_set_value(k, -1, 3);
        mp_rat_mul(pp, k, t);
        amp = ast_MakeBinary(OP_MULT, ast_MakeInt(2), solve_root_rat(t, 2));
        mp_rat_set_value(k, 3, 2);
        mp_rat_div(q, pp, t);
        mp_rat_mul(t, k, t);
        mp_rat_set_value(k, -3, 1);
        mp_rat_div(k, pp, k);
        arg = ast_MakeBinary(OP_MULT, ast_MakeNumber(num_Copy(t)), solve_root_rat(k, 2));
        simplify(arg, SIMP_SOLVE);
        theta = ast_MakeUnary(OP_COS_INV, arg);

        /*the identity passes, but only on the acos and only when it can fold: acos(-1/2)
        is 2pi/3. those all have arg^2 = 1/4, 1/2 or 3/4, and arg^2 is just t^2*k. for
        anything else it was a ms on the PC for nothing*/
        cpi = num_FromInt(0);
        nice = false;
        if(cpi != NULL) {
            mp_rat_mul(t, t, cpi);
            mp_rat_mul(cpi, k, cpi);
            nice = mp_rat_compare_value(cpi, 1, 4) == 0 || mp_rat_compare_value(cpi, 1, 2) == 0
                || mp_rat_compare_value(cpi, 3, 4) == 0;
        }
        simplify(theta, nice ? SIMP_ALL : SIMP_SOLVE);
        folded = nice && theta != NULL && pi_part(theta, cpi);

        for(i = 0; i < 3 && !pcas_cancelled; i++) {
            pcas_ast_t *angle, *r;

            if(folded) {
                /*(c pi - 2pi k)/3 done here, the light simplify leaves 2pi/9 - 4pi/3
                alone. then into 0..pi, cos(-4pi/9) is cos(4pi/9)*/
                mp_rat_set_value(k, -2 * i, 1);
                mp_rat_add(cpi, k, t);
                mp_rat_set_value(k, 1, 3);
                mp_rat_mul(t, k, t);
                mp_rat_set_value(k, 2, 1);
                while(mp_rat_compare_zero(t) < 0)
                    mp_rat_add(t, k, t);
                while(mp_rat_compare(t, k) >= 0)
                    mp_rat_sub(t, k, t);
                if(mp_rat_compare_value(t, 1, 1) > 0)
                    mp_rat_sub(k, t, t);
                angle = ast_MakeBinary(OP_MULT, ast_MakeNumber(num_Copy(t)), ast_MakeSymbol(SYM_PI));
            } else {
                angle = ast_MakeBinary(OP_DIV, ast_Copy(theta), ast_MakeInt(3));
                if(i > 0)
                    angle = ast_MakeBinary(OP_ADD, angle,
                        ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-2 * i), ast_MakeSymbol(SYM_PI)), ast_MakeInt(3)));
            }
            r = ast_MakeBinary(OP_ADD,
                ast_MakeBinary(OP_MULT, ast_Copy(amp), ast_MakeUnary(OP_COS, angle)),
                ast_MakeNumber(num_Copy(shift)));
            simplify(r, SIMP_SOLVE);
            n = solve_add_root(out, n, r);
        }
        ast_Cleanup(amp);
        ast_Cleanup(theta);
        num_Cleanup(cpi);
    } else if(mp_rat_compare_zero(disc) > 0 && complex) {
        n = SOLVE_UNKNOWN; /*1 real root of 3, the complex pair takes minutes to draw on the calculator*/
    } else if(mp_rat_compare_zero(disc) > 0) {
        /*cbrt(-q/2 + sqrt(disc)) + cbrt(-q/2 - sqrt(disc)). the complex pair is
        the two cbrts times the other cube roots of 1, the -i one first*/
        pcas_ast_t *u = cardano_term(mid, disc, 1), *v = cardano_term(mid, disc, -1);

        n = solve_add_root(out, n, cardano_root(u, v, 0, 0, shift));
        /*the pair, for when it draws fast enough
        n = add_root(out, n, cardano_root(u, v, -1, 1, shift));
        n = add_root(out, n, cardano_root(u, v, 1, -1, shift));*/
        ast_Cleanup(u);
        ast_Cleanup(v);
    } else if(mp_rat_compare_zero(pp) == 0) {
        n = solve_add_root(out, n, solve_quadratic_root(shift, shift, 0)); /*p and q both 0, one triple root*/
    } else {
        /*t = 3q/p once and -3q/2p twice*/
        mp_rat_div(q, pp, t);
        mp_rat_set_value(k, 3, 1);
        mp_rat_mul(t, k, t);
        mp_rat_add(t, shift, k);
        n = solve_add_root(out, n, solve_quadratic_root(k, k, 0));
        mp_rat_div(q, pp, t);
        mp_rat_set_value(k, -3, 2);
        mp_rat_mul(t, k, t);
        mp_rat_add(t, shift, k);
        n = solve_add_root(out, n, solve_quadratic_root(k, k, 0));
    }

done:
    num_Cleanup(a);
    num_Cleanup(b);
    num_Cleanup(c);
    num_Cleanup(d);
    num_Cleanup(pp);
    num_Cleanup(q);
    num_Cleanup(disc);
    num_Cleanup(mid);
    num_Cleanup(shift);
    num_Cleanup(t);
    num_Cleanup(k);
    return n;
}

/*every var^2k in f as var^k, false when var turns up any other way (x, x^3). x^4-5x^2+4 -> x^2-5x+4*/
static bool halve_powers(pcas_ast_t *f, Symbol var) {
    pcas_ast_t *c, *p;
    mp_small k, den;

    if(f == NULL)
        return false;
    if(f->type == NODE_SYMBOL)
        return f->op.symbol != var;
    if(f->type != NODE_OPERATOR)
        return true;
    if(isoptype(f, OP_POW) && ast_ChildLength(f) == 2 && ast_ChildGet(f, 0)->type == NODE_SYMBOL && ast_ChildGet(f, 0)->op.symbol == var) { /*an oom can leave a pow one child short*/
        p = ast_ChildGet(f, 1);
        if(p->type != NODE_NUMBER || mp_rat_to_ints(p->op.num, &k, &den) != MP_OK || den != 1 || k % 2 != 0
           || (c = ast_MakeInt(k / 2)) == NULL) /*oom, an x^4 left in would read as a quartic*/
            return false;
        replace_node(p, c);
        return true;
    }
    for(c = ast_ChildGet(f, 0); c != NULL; c = c->next)
        if(!halve_powers(c, var))
            return false;
    return true;
}

static int sign_of(pcas_ast_t *c) {
    return c == NULL || solve_is_zero(c) ? 0 : mp_rat_compare_zero(c->op.num);
}

/*how many of p's m real roots are above 0, exactly. sign changes (descartes) when all deg
  came back, a cardano cubic's one root has the sign of -c0/lead. -1 when it can't tell
  (a cubic with a double root), then it's the decimal. the decimal alone said 3x^4+200000x^2+3
  had real roots, the cancelling in mid +- sqrt(q) flips the sign of a tiny u*/
static int positive_roots(coefs_t *p, int m) {
    int i, changes = 0, last = sign_of(p->lead), s;

    if(p->deg == 3 && m == 1)
        return sign_of(p->c[0]) * last < 0;
    if(m != p->deg && !(p->deg == 2 && m == 1)) /*a quadratic's double root comes back once*/
        return -1;
    for(i = p->deg - 1; i >= 0; i--) {
        s = sign_of(p->c[i]);
        if(s != 0 && s != last) {
            changes++;
            last = s;
        }
    }
    return changes < m ? changes : m;
}

/*only even powers, so a quadratic or cubic in var^2: solve that for u and take +-sqrt(u).
990099x^4-2000099x^2+1010000 has roots past the rational search (its constant is over a million)*/
static int solve_even(pcas_ast_t *f, Symbol var, pcas_ast_t **out, int n, bool complex) {
    pcas_ast_t *g = ast_Copy(f), *u[3] = { NULL }, *dec[3], *r, *neg;  /*quadratic or cubic in u. a SOLVE_MAX array here pushs solve_factor past ix-128, +3.7 KB on the CE*/
    coefs_t p;
    bool have, keep[3];
    int m, i, pos;

    if(g == NULL || !halve_powers(g, var)) {
        ast_Cleanup(g);
        return SOLVE_UNKNOWN;
    }
    simplify(g, SIMP_SOLVE);
    have = solve_read_poly(g, var, &p);
    m = solve_solve_factor(g, var, u, 0, complex);
    pos = have && !complex && m > 0 ? positive_roots(&p, m) : -1;
    if(have)
        solve_coefs_free(&p);
    ast_Cleanup(g);

    for(i = 0; i < 3; i++)
        dec[i] = i < m && !complex && pos < 0 ? approx_number(u[i]) : NULL; /*only the fallback reads them, the cos form ones cost on the calc*/
    /*u smallest first. the quadratic gives them that way, 3 from solve_cubic are always the cos
      form, k = 0 1 2 biggest first*/
    if(m == 3) {
        r = u[0]; u[0] = u[2]; u[2] = r;
        r = dec[0]; dec[0] = dec[2]; dec[2] = r;
    }
    for(i = 0; i < 3; i++) {
        keep[i] = complex && i < m;
        if(!keep[i] && i < m && pos >= 0) /*the pos biggest, no decimals. those tie in float (x^6+20000x^4-40000x^2-1) or aren't there at all*/
            keep[i] = i >= m - pos;
        else if(!keep[i] && i < m) {
            keep[i] = dec[i] != NULL && mp_rat_compare_zero(dec[i]->op.num) >= 0;
        }
    }

    /*the minus ones u going down then the plus ones u going up, in order already. a tiny u's
      decimal is noise so sort_roots can't place it (3x^4-200000x^2+3)*/
    for(i = 2; i >= 0; i--)
        if(keep[i] && !solve_is_zero(u[i]) && n + 1 <= SOLVE_MAX) {
            neg = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, ast_Copy(u[i]), ast_MakeNumber(num_FromFraction(1, 2))));
            simplify(neg, SIMP_ALL);
            n = solve_add_root(out, n, neg);
        }
    for(i = 0; i < 3; i++)
        if(keep[i] && n + 1 <= SOLVE_MAX) {
            r = solve_is_zero(u[i]) ? ast_MakeInt(0) : ast_MakeBinary(OP_POW, ast_Copy(u[i]), ast_MakeNumber(num_FromFraction(1, 2)));
            simplify(r, SIMP_ALL);
            n = solve_add_root(out, n, r);
        }
    for(i = 0; i < 3; i++) {
        ast_Cleanup(dec[i]);
        ast_Cleanup(u[i]);  /*all 3, an unknown m can still leave some*/
    }
    return m < 0 ? m : n;
}

/*x^4 + a x^2 + b, letters in the coefs: quadratic in var^2 then +-sqrt(u) each. no sign test, letters could be anything*/
static int solve_even_sym(pcas_ast_t *f, Symbol var, pcas_ast_t **out, int n) {
    pcas_ast_t *g = ast_Copy(f), *u[2] = { NULL }, *r;
    coefs_t p;
    int m = SOLVE_UNKNOWN, i;

    if(g == NULL || !halve_powers(g, var)) {
        ast_Cleanup(g);
        return SOLVE_UNKNOWN;
    }
    simplify(g, SIMP_SOLVE);
    if(solve_read_poly(g, var, &p)) {
        if(p.deg == 2 && !p.numeric)
            m = solve_solve_quadratic_sym(&p, u, 0);
        solve_coefs_free(&p);
    }
    ast_Cleanup(g);
    for(i = m - 1; i >= 0; i--)
        if(n + 1 <= SOLVE_MAX) {
            r = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, ast_Copy(u[i]), ast_MakeNumber(num_FromFraction(1, 2))));
            simplify(r, SIMP_ALL);
            n = solve_add_root(out, n, r);
        }
    for(i = 0; i < m; i++)
        if(n + 1 <= SOLVE_MAX) {
            r = ast_MakeBinary(OP_POW, ast_Copy(u[i]), ast_MakeNumber(num_FromFraction(1, 2)));
            simplify(r, SIMP_ALL);
            n = solve_add_root(out, n, r);
        }
    for(i = 0; i < 2; i++)
        ast_Cleanup(u[i]);
    return m > 0 ? n : SOLVE_UNKNOWN;
}

/*ax^deg+b under csolve, all deg roots by nth_roots. solve_even's sqrt(+-2i/sqrt(3)) on 3x^4+4 is 1.8M work, this ~18k*/
static int solve_binomial(coefs_t *p, pcas_ast_t **out, int n) {
    pcas_ast_t *c, *root;
    int i;

    if(n + p->deg > SOLVE_MAX)
        return SOLVE_UNKNOWN;
    c = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(p->c[0])), ast_Copy(p->lead));
    if(c == NULL)
        return SOLVE_UNKNOWN;
    root = ast_MakeBinary(OP_POW, c, ast_MakeNumber(num_FromFraction(1, p->deg)));
    if(root == NULL || !solve_nth_roots(root, p->deg, out + n))
        return SOLVE_UNKNOWN;
    for(i = n; i < n + p->deg; i++)
        simplify(out[i], SIMP_ALL);
    return n + p->deg;
}

/*roots of one factor of the factored polynomial, added at out[n]. returns the
new count, or SOLVE_UNKNOWN.*/
int solve_solve_factor(pcas_ast_t *f, Symbol var, pcas_ast_t **out, int n, bool complex) {
    pcas_ast_t *child;
    coefs_t p;

    if(pcas_cancelled || f == NULL) /*oom, or already unwinding*/
        return SOLVE_UNKNOWN;

    if(!has_symbol(f, var))
        return n;

    if(isoptype(f, OP_MULT)) {
        for(child = ast_ChildGet(f, 0); child != NULL && n >= 0; child = child->next)
            n = solve_solve_factor(child, var, out, n, complex);
        return n;
    }
    if(isoptype(f, OP_DIV))
        return has_symbol(ast_ChildGet(f, 1), var) ? SOLVE_UNKNOWN : solve_solve_factor(ast_ChildGet(f, 0), var, out, n, complex);
    if(isoptype(f, OP_POW))
        return solve_solve_factor(ast_ChildGet(f, 0), var, out, n, complex);   /*(X+2)^2: X+2 = 0*/

    if(!solve_read_poly(f, var, &p))
        return SOLVE_UNKNOWN;

    if(p.deg == 1)
        n = solve_add_root(out, n, solve_linear_root(&p));
    else if(p.deg == 2 && p.numeric)
        n = solve_solve_quadratic(&p, out, n, complex);
    else if(p.deg == 2)
        n = solve_solve_quadratic_sym(&p, out, n);
    else if(p.deg == 3 && p.numeric)
        n = solve_cubic(&p, out, n, complex);
    else if((p.deg == 4 || p.deg == 6) && p.numeric && complex && isoptype(f, OP_ADD) && ast_ChildLength(f) == 2 && !solve_is_zero(p.c[0]))
        n = solve_binomial(&p, out, n);
    else if((p.deg == 4 || p.deg == 6) && p.numeric)
        n = solve_even(f, var, out, n, complex);
    else if(p.deg == 4 && !p.numeric)
        n = solve_even_sym(f, var, out, n);
    else
        n = SOLVE_UNKNOWN;      /*other quartics someday, ferrari looks even worse*/

    solve_coefs_free(&p);
    return n;
}
