#include "shared.h"

/*1 when f(-x) is f(x), -1 when it's -f(x), 0 for neither*/
int integ_parity(pcas_ast_t *f, pcas_ast_t *x) {
    pcas_ast_t *m = ast_Copy(f), *neg = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(x)), *d;
    int r = 0, pass;

    substitute(m, x, neg);
    for(pass = 0; pass < 2 && r == 0 && !pcas_cancelled; pass++) {
        d = ast_MakeBinary(OP_ADD, ast_Copy(m), ast_MakeBinary(OP_MULT, ast_MakeInt(pass == 0 ? -1 : 1), ast_Copy(f)));
        simplify(d, SIMP_ALL);
        if(is_ast_int(d, 0))
            r = pass == 0 ? 1 : -1;
        ast_Cleanup(d);
    }
    ast_Cleanup(m);
    ast_Cleanup(neg);
    return r;
}

/*e with x = pt, as a float*/
bool float_at(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t *pt, double *v) {
    pcas_ast_t *c = ast_Copy(e);
    bool ok = false;

    if(c != NULL) {
        substitute(c, x, pt); /*its true is just 'found an x', the e in e^x is fine without one*/
        ok = approx_float(c, v);
    }
    ast_Cleanup(c);
    return ok;
}

/*u over 0 at 41 points from a to b, for what isn't a quadratic (cos(x) in ln(cos(x))). a dip between two points gets through*/
static bool sampled_over_zero(pcas_ast_t *u, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    pcas_ast_t *pt;
    double v;
    int i;
    bool ok = true;

    for(i = 0; i <= 40 && ok; i++) {
        pt = ast_MakeBinary(OP_ADD, ast_Copy(pa), ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_ADD, ast_Copy(pb), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(pa))), ast_MakeInt(i)), ast_MakeInt(40)));
        ok = pt != NULL && float_at(u, x, pt, &v) && v > 1e-9;
        ast_Cleanup(pt);
    }
    return ok;
}

/*for what domain can't pin down: tan sec cot csc of ax+b by where ax+b goes, a root of a quadratic or less by its lowest point (an end or the vertex)*/
static bool fine_between(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    pcas_ast_t *c, *u, *k;
    double ua, ub, lo, hi, off, n, q[3], A, B, C, m, v;
    int i;

    if(e->type != NODE_OPERATOR || !has_symbol(e, x->op.symbol))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!fine_between(c, x, pa, pb))
            return false;

    switch(optype(e)) {
    case OP_TAN: case OP_SEC: case OP_COT: case OP_CSC:
        u = ast_ChildGet(e, 0);
        if((k = integ_linear(u, x)) == NULL)
            return false;
        ast_Cleanup(k);
        if(!float_at(u, x, pa, &ua) || !float_at(u, x, pb, &ub))
            return false;
        lo = ua < ub ? ua : ub;
        hi = ua < ub ? ub : ua;
        off = optype(e) == OP_TAN || optype(e) == OP_SEC ? 1.5707963267949 : 0;
        n = ceil((lo - off) / 3.14159265358979 - 1e-9);
        return off + n * 3.14159265358979 > hi + 1e-9;
    case OP_POW: case OP_ROOT:
        u = isoptype(e, OP_POW) ? ast_ChildGet(e, 0) : ast_ChildGet(e, 1);
        c = isoptype(e, OP_POW) ? ast_ChildGet(e, 1) : NULL;
        if(c != NULL && c->type == NODE_NUMBER && mp_rat_is_integer(c->op.num))
            return true;    /*a whole power, real anywhere*/
        if(isoptype(u, OP_ABS) && (c == NULL || (c->type == NODE_NUMBER && mp_rat_compare_zero(c->op.num) > 0)))
            return true;    /*|u| to a power over 0 or a root of it too*/
        if(!has_symbol(u, x->op.symbol)) /*a^x, real only for a over 0*/
            return float_at(u, x, pa, &v) && v > 0;
        if(c != NULL && c->type == NODE_NUMBER && mp_int_is_odd(mp_rat_denom_ref(c->op.num))) /*x^(1/3) is real for any x*/
            return true;
        /*A x^2 + B x + C off its values at -1 0 1, and 2 to make sure that's all it is*/
        for(i = 0; i < 3; i++) {
            k = ast_MakeInt(i - 1);
            if(k == NULL || !float_at(u, x, k, &q[i])) {
                ast_Cleanup(k);
                return sampled_over_zero(u, x, pa, pb); /*x^(2/3) + 4 has no value at -1*/
            }
            ast_Cleanup(k);
        }
        C = q[1];
        A = (q[0] + q[2]) / 2 - C;
        B = (q[2] - q[0]) / 2;
        k = ast_MakeInt(2);
        if(k == NULL || !float_at(u, x, k, &v) || fabs(v - (4 * A + 2 * B + C)) > 1e-6 * (1 + fabs(v))) {
            ast_Cleanup(k);
            return sampled_over_zero(u, x, pa, pb);
        }
        ast_Cleanup(k);
        if(!float_at(u, x, pa, &ua) || !float_at(u, x, pb, &ub))
            return false;
        m = ua < ub ? ua : ub;
        if(A > 0) { /*the vertex, if it's inside*/
            v = -B / (2 * A);
            if(!float_at(x, x, pa, &lo) || !float_at(x, x, pb, &hi))
                return false;
            if(v > (lo < hi ? lo : hi) && v < (lo < hi ? hi : lo)) {
                if(A * v * v + B * v + C <= 1e-9)
                    return false;
            }
        }
        return m >= -1e-9;
    case OP_LOG:
        return sampled_over_zero(ast_ChildGet(e, 1), x, pa, pb);
    case OP_DIV: case OP_ADD: case OP_MULT: case OP_SIN: case OP_COS: case OP_TAN_INV: case OP_ABS:
        return true;
    default:
        return false;
    }
}

/*h(N) as v0 + per N, false when it isn't a straight line in N*/
static bool family_line(pcas_ast_t *h, double *v0, double *per) {
    pcas_ast_t *n = ast_MakeSymbol(SYM_N), *k[3];
    double v[3];
    bool ok = n != NULL;
    int i;

    for(i = 0; i < 3; i++) {
        k[i] = ast_MakeInt(i);
        ok = ok && k[i] != NULL && float_at(h, n, k[i], &v[i]);
        ast_Cleanup(k[i]);
    }
    ast_Cleanup(n);
    if(!ok)
        return false;
    *v0 = v[0];
    *per = v[1] - v[0];
    return fabs(*per) >= 1e-9 && fabs(v[2] - 2 * v[1] + v[0]) <= 1e-5 * (fabs(v[2]) + fabs(*per));
}

/*first member at or past the lower of a and b, and the spacing*/
static void family_first(double v0, double per, double a, double b, double *first, double *gap) {
    *gap = fabs(per);
    *first = v0 + ceil(((a < b ? a : b) - v0) / *gap - 1e-6) * *gap;
}

/*a hole family h(N), pi/2 + pi N, has none in a to b. straight line in N or it's not trusted*/
static bool family_clear(pcas_ast_t *h, double a, double b) {
    double v0, per, first, gap;

    if(!family_line(h, &v0, &per))
        return false;
    family_first(v0, per, a, b, &first, &gap);
    return first > (a < b ? b : a) + 1e-6 * (fabs(first) + gap); /*floats, so the slack scales with the numbers*/
}

/*f defined the whole way from a to b, so F(b) - F(a) is the area. 1/x^2 from -1 to 1 would come out -2.
false for a hole or a bound in between, or anything domain can't pin down that fine_between can't either*/
bool defined_across(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    domain_t d;
    double a, b, t, h;
    bool ok;
    int i;

    if(inf_sign(pa) != 0 || inf_sign(pb) != 0)
        return false;
    if(!approx_double(pa, &a) || !approx_double(pb, &b)) { /*letter in a bound, ok when f is defined everywhere (x^2 from 0 to t)*/
        ok = domain(f, x->op.symbol, &d) && !d.empty && !d.partial && d.lower == NULL && d.upper == NULL && d.nholes == 0;
        domain_free(&d);
        return ok;
    }
    if(!domain(f, x->op.symbol, &d))
        return false;
    if(a > b) {
        t = a;
        a = b;
        b = t;
    }
    ok = !d.empty;
    if(ok && d.partial) /*and f there at both ends, 1/sqrt(9-x^2) at 3 isn't*/
        ok = fine_between(f, x, pa, pb) && float_at(f, x, pa, &h) && float_at(f, x, pb, &h);
    if(ok && d.lower != NULL)
        ok = approx_double(d.lower, &h) && (d.lower_open ? a > h : a >= h);
    if(ok && d.upper != NULL)
        ok = approx_double(d.upper, &h) && (d.upper_open ? b < h : b <= h);
    for(i = 0; i < d.nholes && ok; i++) {
        if(has_symbol(d.holes[i], SYM_N)) /*a family, tan's pi/2 + pi n*/
            ok = family_clear(d.holes[i], a, b);
        else
            ok = approx_double(d.holes[i], &h) && (h < a || h > b);
    }
    domain_free(&d);
    return ok;
}

bool integ_defined_between(pcas_ast_t *I) {
    return defined_across(ast_ChildGet(I, 0), ast_ChildGet(I, 1), ast_ChildGet(I, 2), ast_ChildGet(I, 3));
}

/*F at the kth member of h(N), moved 1/100 to a side (-1 or 1)*/
static bool beside_hole(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *h, int k, int side, double *v) {
    pcas_ast_t *n = ast_MakeSymbol(SYM_N), *at = ast_Copy(h), *kn = ast_MakeInt(k), *p;
    bool ok = false;

    if(n != NULL && at != NULL && kn != NULL) {
        substitute(at, n, kn);
        p = ast_MakeBinary(OP_ADD, at, ast_MakeBinary(OP_DIV, ast_MakeInt(side), ast_MakeInt(100)));
        at = NULL; /*p has it*/
        ok = p != NULL && float_at(F, x, p, v) && fabs(*v) < 1e30;
        ast_Cleanup(p);
    }
    ast_Cleanup(n);
    ast_Cleanup(at);
    ast_Cleanup(kn);
    return ok;
}

/*F's two sides of the kth member of h(N) come out close. 1/100 away cuz the floats go bad closer in, tan(x) - sec(x) was off by 8e-3 at 1/100000*/
static bool continuous_at(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *h, int k) {
    double l, r;

    return beside_hole(F, x, h, k, -1, &l) && beside_hole(F, x, h, k, 1, &r) && fabs(r - l) <= 5e-2 * (1 + fabs(l));
}

/*a bound as a float, inf and -inf as +-1e300*/
static bool bound_value(pcas_ast_t *p, double *v) {
    if(inf_sign(p) == 0)
        return approx_double(p, v);
    *v = inf_sign(p) * 1e300;
    return true;
}

/*F has a hole family of its own (tan(x/2) from 1/(2+cos(x))) and jumps at a member between a and b, so F(b) - F(a) isn't the area. tan(x) - sec(x) has holes too but no jump. a memeber right at a or b counts as one (ends_count), F isnt there. an improper integral takes it as a limit instead*/
static bool jumps(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb, bool ends_count) {
    domain_t d;
    double a, b, v0, per, m, gap, lo, hi, slack;
    bool jump = false, at_end;
    int i, j, k;

    if(!bound_value(pa, &a) || !bound_value(pb, &b) || !domain(F, x->op.symbol, &d))
        return false;
    lo = a < b ? a : b;
    hi = a < b ? b : a;
    for(i = 0; i < d.nholes && !jump; i++) {
        if(!has_symbol(d.holes[i], SYM_N) || family_clear(d.holes[i], a, b))
            continue;
        if(!family_line(d.holes[i], &v0, &per)) {
            jump = true;
            continue;
        }
        family_first(v0, per, a, b, &m, &gap);
        for(j = 0; m <= hi + 1e-6 * (fabs(m) + gap) && !jump; j++, m += gap) {
            slack = 1e-6 * (fabs(m) + gap);
            k = (int)floor((m - v0) / per + 0.5); /*which N it is, 8 members is as many as it looks at*/
            at_end = fabs(m - lo) < slack || fabs(m - hi) < slack;
            jump = j == 8 || (at_end ? ends_count : !continuous_at(F, x, d.holes[i], k));
        }
    }
    domain_free(&d);
    return jump;
}

bool integ_jumps_between(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    return jumps(F, x, pa, pb, true);
}

/*F(b) - F(a), F taken. F in brackets with the ends, the pluged in line, each end worked out alone, then what it comes to*/
pcas_ast_t *integ_between(pcas_ast_t *I, pcas_ast_t *F, steps_t *s) {
    pcas_ast_t *x = ast_ChildGet(I, 1), *top = ast_Copy(F), *d, *tv = NULL, *fv = NULL;
    step_t *l;

    if(top != NULL)
        substitute(top, x, ast_ChildGet(I, 3));
    substitute(F, x, ast_ChildGet(I, 2));
    if(s != NULL && s->n > 0 && top != NULL) { /*the ends alone, kept only if working them out changed something*/
        tv = ast_Copy(top);
        fv = ast_Copy(F);
        if(tv != NULL && fv != NULL) {
            simplify(tv, SIMP_ALL);
            simplify(fv, SIMP_ALL);
        }
        if(tv == NULL || fv == NULL || pcas_cancelled || (steps_same(tv, top) && steps_same(fv, F))) {
            ast_Cleanup(tv);
            ast_Cleanup(fv);
            tv = fv = NULL;
        }
    }
    d = ast_MakeBinary(OP_ADD, top, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), F));
    if(d == NULL) {
        ast_Cleanup(tv);
        ast_Cleanup(fv);
        return NULL;
    }
    if(s != NULL && s->n > 0) {
        l = &s->line[s->n - 1];
        if(l->level == 0 && l->from == NULL) { /*the antiderivative as [F] from a to b, both or neither*/
            l->from = ast_Copy(ast_ChildGet(I, 2));
            l->to = ast_Copy(ast_ChildGet(I, 3));
            if(l->from == NULL || l->to == NULL) {
                ast_Cleanup(l->from);
                ast_Cleanup(l->to);
                l->from = l->to = NULL;
            }
        }
        steps_rule(l, "F(b) - F(a)");
        if((l = steps_expr(s, ast_Copy(d))) != NULL)
            l->as_is = true; /*F(b) first like on paper, sorted it puts the minus first*/
    }
    /*each end worked out before they meet, -ln(a)/2 - -ln(abs(cos(0)))/2 would join the two logs into ln(1/a) before the cos(0) is a 1*/
    if(ast_ChildLength(d) == 2 && ast_ChildLength(ast_ChildGet(d, 1)) == 2) {
        pcas_ast_t *te = ast_ChildGet(d, 0), *fe = ast_ChildGet(ast_ChildGet(d, 1), 1);

        simplify(te, SIMP_ALL);
        simplify(fe, SIMP_ALL);
    }
    simplify(d, SIMP_ALL);
    if(tv != NULL) { /*512/3 - 0, unless that already reads as the answer (sqrt(2) - 1)*/
        bool plain = fv->type == NODE_NUMBER && mp_rat_compare_zero(fv->op.num) != 0; /*a number goes in as its negative, 0 stays - 0*/
        pcas_ast_t *neg, *mid;

        if(plain) {
            mp_rat_neg(fv->op.num, fv->op.num);
            neg = fv;
        } else {
            neg = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), fv);
        }
        mid = ast_MakeBinary(OP_ADD, tv, neg);

        tv = fv = NULL;
        if(mid != NULL && steps_same(mid, d))
            ast_Cleanup(mid);
        else if((l = steps_expr(s, mid)) != NULL) /*frees mid itself when the page is full*/
            l->as_is = true;
    }
    ast_Cleanup(tv);
    ast_Cleanup(fv);
    if(s != NULL && steps_expr(s, ast_Copy(d)) == NULL) { /*page full, it would end without the answer*/
        ast_Cleanup(d);
        return NULL;
    }
    return d;
}

/*bounds that are each other's negative, -pi/4 and pi/4*/
static bool symmetric_bounds(pcas_ast_t *I) {
    pcas_ast_t *s;
    double a, b;
    bool ok;

    if(approx_double(ast_ChildGet(I, 2), &a) && approx_double(ast_ChildGet(I, 3), &b) && fabs(a + b) > 1e-9 * (fabs(a) + fabs(b)))
        return false; /*most aren't, and the simplify below isn't free*/
    s = ast_MakeBinary(OP_ADD, ast_Copy(ast_ChildGet(I, 2)), ast_Copy(ast_ChildGet(I, 3)));
    if(s == NULL)
        return false;
    simplify(s, SIMP_ALL);
    ok = is_ast_int(s, 0);
    ast_Cleanup(s);
    return ok;
}

/*from -a to a an odd term (x^3, x^8 tan(x)) comes to 0. f without them, new. NULL when none is odd*/
static pcas_ast_t *without_odd_terms(pcas_ast_t *f, pcas_ast_t *x) {
    pcas_ast_t *rest = ast_MakeOperator(OP_ADD), *flip = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(x)), *t, *g, *out;
    pcas_ast_t *pt = ast_MakeBinary(OP_DIV, ast_MakeInt(7), ast_MakeInt(10));
    double v;
    bool dropped = false, skip;

    if(rest == NULL || flip == NULL || pt == NULL) { /*oom*/
        ast_Cleanup(rest);
        ast_Cleanup(flip);
        ast_Cleanup(pt);
        return NULL;
    }
    for(t = isoptype(f, OP_ADD) ? ast_ChildGet(f, 0) : f; t != NULL; t = t == f ? NULL : t->next) {
        g = ast_Copy(t);
        if(g != NULL)
            substitute(g, x, flip);
        g = ast_MakeBinary(OP_ADD, g, ast_Copy(t)); /*f(-x) + f(x)*/
        if(g == NULL) { /*oom*/
            ast_Cleanup(rest);
            ast_Cleanup(flip);
            ast_Cleanup(pt);
            return NULL;
        }
        skip = float_at(g, x, pt, &v) && fabs(v) > 1e-6; /*plainly not odd at 0.7, no simplify needed*/
        if(!skip)
            simplify(g, SIMP_ALL);
        if(!skip && is_ast_int(g, 0))
            dropped = true;
        else
            ast_ChildAppend(rest, ast_Copy(t));
        ast_Cleanup(g);
    }
    ast_Cleanup(flip);
    ast_Cleanup(pt);
    if(!dropped || pcas_cancelled) {
        ast_Cleanup(rest);
        return NULL;
    }
    if(ast_ChildLength(rest) <= 1) { /*a lone one or none*/
        out = ast_ChildLength(rest) == 1 ? ast_Copy(ast_ChildGet(rest, 0)) : ast_MakeInt(0);
        ast_Cleanup(rest);
        return out;
    }
    return rest;
}

/*the limit of F at p from inside (side 1 from above, -1 from below, nothing for an infinite p), worked out, new*/
static pcas_ast_t *end_limit(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *p, int side) {
    pcas_ast_t *l = ast_MakeOperator(OP_LIMIT);

    if(l == NULL) /*oom*/
        return NULL;
    ast_ChildAppend(l, ast_Copy(F));
    ast_ChildAppend(l, ast_Copy(x));
    ast_ChildAppend(l, ast_Copy(p));
    if(inf_sign(p) == 0)
        ast_ChildAppend(l, ast_MakeInt(side));
    simplify(l, SIMP_ALL);
    return l;
}

/*what a limit came to: 0 a finite value, 1 inf, -1 -inf, 2 no limit, 3 not worked out*/
static int end_kind(pcas_ast_t *v) {
    if(v == NULL || has_operator(v, OP_LIMIT))
        return 3;
    if(v->type == NODE_SYMBOL && v->op.symbol == SYM_DNE)
        return 2;
    if(inf_sign(v) != 0)
        return inf_sign(v);
    return has_symbol(v, SYM_INF) || has_symbol(v, SYM_DNE) ? 3 : 0;
}

/*an odd polynomial over a polynomial that dies away like x^-2 or faster: each half of the whole line converges and they cancel. f is already known to have no holes*/
static bool odd_and_decaying(pcas_ast_t *f, pcas_ast_t *x) {
    int top, bottom;

    if(!isoptype(f, OP_DIV) || ast_ChildLength(f) != 2 || !integ_numbers_and(f, x->op.symbol))
        return false;
    top = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    bottom = poly_degree(ast_ChildGet(f, 1), x->op.symbol, NULL);
    return top >= 0 && bottom - top >= 2 && integ_parity(f, x) == -1;
}

/*q of e^q, NULL when g isn't a power of e*/
static pcas_ast_t *e_exponent(pcas_ast_t *g) {
    if(isoptype(g, OP_POW) && ast_ChildGet(g, 0)->type == NODE_SYMBOL && ast_ChildGet(g, 0)->op.symbol == SYM_EULER)
        return ast_ChildGet(g, 1);
    return NULL;
}

/*what's left of a product once e^q is out: numbers free of var go into *k, var and var^n add to *m. false for anything else*/
static bool gauss_rest(pcas_ast_t *g, Symbol var, pcas_ast_t **k, int *m) {
    pcas_ast_t *c, *p;
    double v;

    if(!has_symbol(g, var)) {
        *k = *k == NULL ? ast_Copy(g) : ast_MakeBinary(OP_MULT, *k, ast_Copy(g));
        return true;
    }
    if(g->type == NODE_SYMBOL && g->op.symbol == var) {
        (*m)++;
        return true;
    }
    if(isoptype(g, OP_POW) && (c = ast_ChildGet(g, 0))->type == NODE_SYMBOL && c->op.symbol == var && (p = ast_ChildGet(g, 1))->type == NODE_NUMBER
       && approx_double(p, &v) && v >= 1 && v <= 20 && v == floor(v)) {
        *m += (int)v;
        return true;
    }
    if(!isoptype(g, OP_MULT))
        return false;
    for(c = ast_ChildGet(g, 0); c != NULL; c = c->next)
        if(!gauss_rest(c, var, k, m))
            return false;
    return true;
}

/*k x^m e^(-A x^2 + B x + C) over the whole line: k sqrt(pi/A) e^(C + B^2/(4A)), times (m-1)!!/(2A)^(m/2) for even m (B 0), 0 for odd m. half of that from 0 or to 0. k free of x, A a number over 0. NULL if not that, new*/
static pcas_ast_t *gaussian(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    pcas_ast_t *q = NULL, *k = NULL, *c[3], *A, *B, *C, *res, *ch;
    bool whole = inf_sign(pa) == -1 && inf_sign(pb) == 1, flip = false, ok = true;
    bool half = (is_ast_int(pa, 0) && inf_sign(pb) == 1) || (inf_sign(pa) == -1 && is_ast_int(pb, 0));
    double av, bv;
    long df = 1, i;
    int m = 0;

    if(!whole && !half)
        return NULL;
    if(isoptype(f, OP_DIV) && (q = e_exponent(ast_ChildGet(f, 1))) != NULL) { /*x^2/e^(x^2)*/
        flip = true;
        ok = gauss_rest(ast_ChildGet(f, 0), x->op.symbol, &k, &m);
    } else if(isoptype(f, OP_MULT)) {
        for(ch = ast_ChildGet(f, 0); ch != NULL && ok; ch = ch->next) {
            if(q == NULL && e_exponent(ch) != NULL)
                q = e_exponent(ch);
            else
                ok = gauss_rest(ch, x->op.symbol, &k, &m);
        }
    } else {
        q = e_exponent(f);
    }
    if(q == NULL || !ok) {
        ast_Cleanup(k);
        return NULL;
    }
    q = ast_Copy(q);
    expand(q, EXP_ALL); /*-(x - 1)^2 and -x^2/2*/
    simplify(q, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
    if(poly_degree(q, x->op.symbol, NULL) != 2 || poly_coefs(q, x->op.symbol, c) != 2) {
        ast_Cleanup(q);
        ast_Cleanup(k);
        return NULL;
    }
    ast_Cleanup(q);
    A = integ_coef_copy(c[2]);
    B = integ_coef_copy(c[1]);
    C = integ_coef_copy(c[0]);
    ast_Cleanup(c[0]);
    ast_Cleanup(c[1]);
    ast_Cleanup(c[2]);
    if(!flip) { /*the exponent is -A x^2 ...*/
        A = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), A);
    } else { /*... and for k/e^q it is -q, q = A x^2 + B x + C*/
        B = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), B);
        C = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), C);
    }
    if(!approx_double(A, &av) || av <= 0 || !approx_double(B, &bv) || ((half || m > 0) && fabs(bv) > 1e-12) || (m % 2 == 1 && !whole)) {
        ast_Cleanup(A);
        ast_Cleanup(B);
        ast_Cleanup(C);
        ast_Cleanup(k);
        return NULL;
    }
    if(m % 2 == 1) { /*odd m*/
        ast_Cleanup(A);
        ast_Cleanup(B);
        ast_Cleanup(C);
        ast_Cleanup(k);
        return ast_MakeInt(0);
    }
    res = ast_MakeBinary(OP_MULT, sqrt_of(ast_MakeBinary(OP_DIV, ast_MakeSymbol(SYM_PI), ast_Copy(A))),
                         ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER),
                                        ast_MakeBinary(OP_ADD, C, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, B, ast_MakeInt(2)), ast_MakeBinary(OP_MULT, ast_MakeInt(4), ast_Copy(A))))));
    if(m > 0) {
        for(i = m - 1; i > 1; i -= 2)
            df *= i;
        res = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(df), ast_MakeBinary(OP_POW, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(A)), ast_MakeInt(m / 2))), res);
    }
    ast_Cleanup(A);
    if(k != NULL)
        res = ast_MakeBinary(OP_MULT, k, res);
    if(half)
        res = ast_MakeBinary(OP_DIV, res, ast_MakeInt(2));
    simplify(res, SIMP_ALL);
    return res;
}

/*sin(a x)/x is pi/2 from 0 to inf (pi over the whole line, a > 0), sin(a x)^2/x^2 is a pi/2 (a pi). NULL if not that, new*/
static pcas_ast_t *dirichlet(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    bool whole = inf_sign(pa) == -1 && inf_sign(pb) == 1, half = is_ast_int(pa, 0) && inf_sign(pb) == 1;
    pcas_ast_t *top, *bot, *arg, *c[3], *res;
    bool square;
    double av;

    if(!isoptype(f, OP_DIV) || (!whole && !half))
        return NULL;
    top = ast_ChildGet(f, 0);
    bot = ast_ChildGet(f, 1);
    square = isoptype(top, OP_POW) && is_ast_int(ast_ChildGet(top, 1), 2) && isoptype(bot, OP_POW) && is_ast_int(ast_ChildGet(bot, 1), 2);
    if(square) {
        top = ast_ChildGet(top, 0);
        bot = ast_ChildGet(bot, 0);
    }
    if(!isoptype(top, OP_SIN) || bot->type != NODE_SYMBOL || bot->op.symbol != x->op.symbol)
        return NULL;
    arg = ast_ChildGet(top, 0);
    if(poly_degree(arg, x->op.symbol, NULL) != 1 || poly_coefs(arg, x->op.symbol, c) != 1)
        return NULL;
    if((c[0] != NULL && !is_ast_int(c[0], 0)) || c[1] == NULL || !approx_double(c[1], &av) || av <= 0) { /*no constant term comes back NULL*/
        ast_Cleanup(c[0]);
        ast_Cleanup(c[1]);
        return NULL;
    }
    ast_Cleanup(c[0]);
    res = ast_MakeSymbol(SYM_PI);
    if(square)
        res = ast_MakeBinary(OP_MULT, c[1], res);
    else
        ast_Cleanup(c[1]);
    if(half)
        res = ast_MakeBinary(OP_DIV, res, ast_MakeInt(2));
    simplify(res, SIMP_ALL);
    return res;
}

/*the integral of f from a to b where f has a hole at an end or inside, or a bound is inf: F at each end as a limit from inside, a piece at a time between the holes. a piece that doesnt setle makes the whole thing inf, -inf (all the same way) or dne. NULL when it can't tell. new*/
pcas_ast_t *integ_improper(pcas_ast_t *I) {
    pcas_ast_t *f = ast_ChildGet(I, 0), *x = ast_ChildGet(I, 1), *pa = ast_ChildGet(I, 2), *pb = ast_ChildGet(I, 3);
    pcas_ast_t *pts[SOLVE_MAX + 2], *J, *F, *hi, *lo, *total = NULL;
    domain_t d;
    double a, b, h;
    int n = 0, i, ka, kb;
    bool ok = true, unsure = false, none = false, up = false, down = false;

    if((J = gaussian(f, x, pa, pb)) != NULL || (J = dirichlet(f, x, pa, pb)) != NULL)
        return J;
    if(!bound_value(pa, &a) || !bound_value(pb, &b) || !(a < b) || !domain(f, x->op.symbol, &d))
        return NULL;
    if(d.empty || d.partial || (d.lower != NULL && (!approx_double(d.lower, &h) || h > a + 1e-9)) || (d.upper != NULL && (!approx_double(d.upper, &h) || h < b - 1e-9)))
        ok = false;
    pts[n++] = pa;
    for(i = 0; ok && i < d.nholes; i++) {
        if(has_symbol(d.holes[i], SYM_N)) { /*tan's pi/2 + pi N, fine when none is inside (an end is a limit)*/
            double v0, per, first, gap, tol;

            ok = family_line(d.holes[i], &v0, &per);
            if(ok) {
                family_first(v0, per, a, b, &first, &gap);
                tol = 1e-5 * (fabs(a) + fabs(b) + gap); /*the family comes out of floats*/
                ok = first >= b - tol || (first <= a + tol && first + gap >= b - tol); /*the first is past b, or at a with the next one past b*/
            }
        } else if(!approx_double(d.holes[i], &h))
            ok = false;
        else if(h > a + 1e-9 && h < b - 1e-9 && n < SOLVE_MAX + 1)
            pts[n++] = d.holes[i];
    }
    pts[n++] = pb;
    if(!ok) {
        domain_free(&d);
        return NULL;
    }
    if(n == 2 && inf_sign(pa) == -1 && inf_sign(pb) == 1 && odd_and_decaying(f, x)) { /*no antiderivative needed, a big one's limits run for minutes*/
        domain_free(&d);
        return ast_MakeInt(0);
    }
    J = integ_integral(ast_Copy(f), x);
    F = J != NULL ? integ_integral_of(J, NULL) : NULL;
    ast_Cleanup(J);
    for(i = 0; F != NULL && i + 1 < n && !pcas_cancelled && !unsure; i++) {
        lo = end_limit(F, x, pts[i], 1);
        hi = end_limit(F, x, pts[i + 1], -1);
        ka = end_kind(lo);
        kb = end_kind(hi);
        if(ka == 3 || kb == 3 || jumps(F, x, pts[i], pts[i + 1], false)) { /*F's own jumps (tan(x/2)) aren't area, at an end it's a limit*/
            unsure = true;
        } else if(ka == 2 || kb == 2 || (ka != 0 && ka == kb)) { /*no limit, or inf - inf*/
            none = true;
        } else if(ka != 0 || kb != 0) { /*one end runs off and so does the piece, F(b) - F(a) with the sign that comes out*/
            if((ka != 0 ? -ka : kb) > 0)
                up = true;
            else
                down = true;
        } else {
            total = ast_MakeBinary(OP_ADD, total == NULL ? ast_MakeInt(0) : total, ast_MakeBinary(OP_ADD, ast_Copy(hi), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(lo))));
        }
        ast_Cleanup(lo);
        ast_Cleanup(hi);
    }
    domain_free(&d);
    if(F == NULL || unsure || pcas_cancelled) {
        ast_Cleanup(F);
        ast_Cleanup(total);
        return NULL;
    }
    ast_Cleanup(F);
    if(none || (up && down)) {
        ast_Cleanup(total);
        return ast_MakeSymbol(SYM_DNE);
    }
    if(up || down) {
        ast_Cleanup(total);
        return up ? ast_MakeSymbol(SYM_INF) : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeSymbol(SYM_INF));
    }
    simplify(total, SIMP_ALL);
    return total;
}

/*integral(f, x, lo, hi) with f taken, the rest copied*/
pcas_ast_t *integ_integral_between(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *lo, pcas_ast_t *hi) {
    pcas_ast_t *I = ast_MakeOperator(OP_INTEGRAL);

    if(I == NULL) {
        ast_Cleanup(f);
        return NULL;
    }
    ast_ChildAppend(I, f);
    ast_ChildAppend(I, ast_Copy(x));
    ast_ChildAppend(I, ast_Copy(lo));
    ast_ChildAppend(I, ast_Copy(hi));
    if(ast_ChildLength(I) != 4) { /*a copy that couldn't be made*/
        ast_Cleanup(I);
        return NULL;
    }
    return I;
}

/*|sec(u)| and |csc(u)| in f with the sign they have at the middle of a to b. they are never 0 and the integral is only here when f is defined across, so that sign is all of it. true when one changed*/
static bool abs_reciprocal(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    pcas_ast_t *c, *mid;
    double v;
    bool changed = false;

    if(f->type != NODE_OPERATOR)
        return false;
    for(c = ast_ChildGet(f, 0); c != NULL; c = c->next)
        changed |= abs_reciprocal(c, x, pa, pb);
    if(!isoptype(f, OP_ABS) || (!isoptype(ast_ChildGet(f, 0), OP_SEC) && !isoptype(ast_ChildGet(f, 0), OP_CSC)) || !has_symbol(f, x->op.symbol))
        return changed;
    mid = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(pa), ast_Copy(pb)), ast_MakeInt(2));
    if(mid == NULL || !float_at(ast_ChildGet(f, 0), x, mid, &v) || fabs(v) < 1e-9) {
        ast_Cleanup(mid);
        return changed;
    }
    ast_Cleanup(mid);
    c = ast_Copy(ast_ChildGet(f, 0));
    replace_node(f, v > 0 ? c : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), c));
    return true;
}

/*an integral from a to b with an |u| in it, a term or a constant multiple at a time, and a from b to a the other way round. true when e became that*/
static bool abs_linear(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *lo = ast_ChildGet(e, 2), *hi = ast_ChildGet(e, 3), *sum, *c, *rest, *t;
    double a, b;

    if((!has_operator(f, OP_ABS) && !has_operator(f, OP_INT) && !has_operator(f, OP_CEIL) && !has_operator(f, OP_SIGN)) || x->type != NODE_SYMBOL)
        return false;
    if(isoptype(f, OP_ADD)) {
        if((sum = ast_MakeOperator(OP_ADD)) == NULL)
            return false;
        for(t = ast_ChildGet(f, 0); t != NULL; t = t->next)
            ast_ChildAppend(sum, integ_integral_between(ast_Copy(t), x, lo, hi));
        replace_node(e, sum);
        return true;
    }
    if(isoptype(f, OP_MULT) && (c = integ_constant_part(f, x, &rest)) != NULL)
        sum = ast_MakeBinary(OP_MULT, c, integ_integral_between(rest, x, lo, hi));
    else if(approx_double(lo, &a) && approx_double(hi, &b) && a > b)
        sum = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), integ_integral_between(ast_Copy(f), x, hi, lo));
    else
        return false;
    if(sum == NULL) /*oom*/
        return false;
    replace_node(e, sum);
    return true;
}

#define CUTS_MAX 40

/*the roots of q strictly inside (a, b) as exact trees in cut[*cuts ...], smallest first. a root family (pi N) gives its members in there. false when solve can't tell or there are too many*/
static bool abs_cuts(pcas_ast_t *q, pcas_ast_t *x, double a, double b, pcas_ast_t **cut, int *cuts) {
    pcas_ast_t *roots[SOLVE_MAX], *qs, *nv, *at, *m;
    double r, v0, per, first, gap, vals[CUTS_MAX], t;
    int n, k, i, j, found = 0;
    bool ok = true;

    memset(roots, 0, sizeof roots);
    if((qs = ast_Copy(q)) == NULL)
        return false;
    n = solve(qs, x->op.symbol, roots);
    ast_Cleanup(qs);
    if(n < 0) /*every value is a root, or it can't tell*/
        return false;
    for(k = 0; k < n; k++) {
        if(!ok || pcas_cancelled) {
            ast_Cleanup(roots[k]);
        } else if(has_symbol(roots[k], SYM_N)) {
            ok = family_line(roots[k], &v0, &per);
            if(ok) {
                family_first(v0, per, a, b, &first, &gap);
                for(t = first; ok && t < b - 1e-9; t += gap) {
                    if(t <= a + 1e-9)
                        continue;
                    nv = ast_MakeSymbol(SYM_N);
                    at = ast_MakeInt((long)floor((t - v0) / per + 0.5));
                    m = ast_Copy(roots[k]);
                    substitute(m, nv, at);
                    ast_Cleanup(nv);
                    ast_Cleanup(at);
                    simplify(m, SIMP_ALL);
                    ok = found < CUTS_MAX - 2;
                    if(ok) {
                        vals[found] = t;
                        cut[*cuts + found++] = m;
                    } else {
                        ast_Cleanup(m);
                    }
                }
            }
            ast_Cleanup(roots[k]);
        } else if(approx_double(roots[k], &r) && r > a && r < b && found < CUTS_MAX - 2) {
            vals[found] = r;
            cut[*cuts + found++] = roots[k];
        } else {
            ok = ok && !has_symbol(roots[k], SYM_I); /*a root that's not a number at all*/
            ast_Cleanup(roots[k]);
        }
    }
    for(i = 1; i < found; i++) { /*sorted, a few of them*/
        for(j = i; j > 0 && vals[j] < vals[j - 1]; j--) {
            t = vals[j];
            vals[j] = vals[j - 1];
            vals[j - 1] = t;
            m = cut[*cuts + j];
            cut[*cuts + j] = cut[*cuts + j - 1];
            cut[*cuts + j - 1] = m;
        }
    }
    for(i = 0; i < found; i++) { /*the same root twice (x = 0 from two families)*/
        if(i > 0 && fabs(vals[i] - vals[i - 1]) < 1e-9 * (1 + fabs(vals[i]))) {
            ast_Cleanup(cut[*cuts + i]);
            cut[*cuts + i] = NULL;
        }
    }
    for(i = j = 0; i < found; i++)
        if(cut[*cuts + i] != NULL)
            cut[*cuts + j++] = cut[*cuts + i];
    if(!ok) { /*the ones from this call, the caller owns what it put in before*/
        for(i = 0; i < j; i++)
            ast_Cleanup(cut[*cuts + i]);
        return false;
    }
    *cuts += j;
    return true;
}

/*integral(|q|, x, a, b), q not linear with numbers for a and b: cut at the roots of q inside (a, b), a piece each of q or -q by the sign in the middle of it. true when e became that sum*/
static bool abs_pieces(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *q, *cut[CUTS_MAX], *sum, *piece, *g;
    double a, b, mid, v;
    int cuts = 0, i;

    if(!isoptype(f, OP_ABS) || x->type != NODE_SYMBOL)
        return false;
    q = ast_ChildGet(f, 0);
    if(poly_degree(q, x->op.symbol, NULL) == 1 || !has_symbol(q, x->op.symbol) || !approx_double(ast_ChildGet(e, 2), &a) || !approx_double(ast_ChildGet(e, 3), &b) || !(a < b))
        return false;
    cut[cuts++] = ast_Copy(ast_ChildGet(e, 2));
    if(!abs_cuts(q, x, a, b, cut, &cuts)) {
        ast_Cleanup(cut[0]);
        return false;
    }
    cut[cuts++] = ast_Copy(ast_ChildGet(e, 3));
    sum = ast_MakeOperator(OP_ADD);
    for(i = 0; sum != NULL && i + 1 < cuts; i++) {
        approx_double(cut[i], &mid);
        approx_double(cut[i + 1], &v);
        mid = (mid + v) / 2;
        if(!number_at(q, x, mid, &v)) {
            ast_Cleanup(sum);
            sum = NULL;
            break;
        }
        g = ast_Copy(q);
        if(g == NULL) {
            ast_Cleanup(sum);
            sum = NULL;
            break;
        }
        piece = integ_integral_between(v < 0 ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), g) : g, x, cut[i], cut[i + 1]);
        ast_ChildAppend(sum, piece);
    }
    for(i = 0; i < cuts; i++)
        ast_Cleanup(cut[i]);
    if(sum == NULL)
        return false;
    replace_node(e, sum);
    return true;
}

/*c (hi - lo) for one stretch of a step function f, c = f at the middle of it. NULL on oom*/
static pcas_ast_t *step_piece(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *lo, pcas_ast_t *hi) {
    pcas_ast_t *mid = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(lo), ast_Copy(hi)), ast_MakeInt(2)), *c = ast_Copy(f);

    if(c == NULL || mid == NULL || !substitute(c, x, mid)) {
        ast_Cleanup(c);
        ast_Cleanup(mid);
        return NULL;
    }
    ast_Cleanup(mid);
    simplify(c, SIMP_ALL);
    return ast_MakeBinary(OP_MULT, c, ast_MakeBinary(OP_ADD, ast_Copy(hi), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(lo))));
}

/*integral of int(x), ceil(x) or sign(x) from a to b, numbers: a piece between each two jumps (the whole numbers, or 0 for sign). true when e became that sum*/
static bool step_pieces(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *sum, *prev, *next, *piece;
    double a, b;
    long k, first, last;
    bool sign = isoptype(f, OP_SIGN);

    if((!sign && !isoptype(f, OP_INT) && !isoptype(f, OP_CEIL)) || x->type != NODE_SYMBOL || !ast_Compare(ast_ChildGet(f, 0), x))
        return false;
    if(!approx_double(ast_ChildGet(e, 2), &a) || !approx_double(ast_ChildGet(e, 3), &b) || a == b)
        return false;
    if(a > b) { /*the other way round is minus the same*/
        sum = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), integ_integral_between(ast_Copy(f), x, ast_ChildGet(e, 3), ast_ChildGet(e, 2)));
        if(sum == NULL)
            return false;
        replace_node(e, sum);
        return true;
    }
    if(b - a > 200 || fabs(a) > 1e6 || fabs(b) > 1e6)
        return false;
    first = sign ? 0 : (long)floor(a) + 1;
    last = sign ? 0 : (long)ceil(b) - 1;
    if(sign && !(a < 0 && b > 0))
        first = 1; /*no jump in there*/
    if((sum = ast_MakeOperator(OP_ADD)) == NULL)
        return false;
    prev = ast_Copy(ast_ChildGet(e, 2));
    for(k = first; k <= last && !pcas_cancelled; k++) {
        next = ast_MakeInt(k);
        piece = step_piece(f, x, prev, next);
        ast_Cleanup(prev);
        prev = next;
        if(piece == NULL) {
            ast_Cleanup(sum);
            ast_Cleanup(prev);
            return false;
        }
        ast_ChildAppend(sum, piece);
    }
    piece = step_piece(f, x, prev, ast_ChildGet(e, 3));
    ast_Cleanup(prev);
    if(piece == NULL || pcas_cancelled) {
        ast_Cleanup(piece);
        ast_Cleanup(sum);
        return false;
    }
    ast_ChildAppend(sum, piece);
    replace_node(e, sum);
    return true;
}

bool eval_integral_nodes(pcas_ast_t *e) {
    pcas_ast_t *c, *F, *G;
    bool changed = false;
    int room = 100; /*antiderivative size limit, the test ones are 51 at most*/

    if(pcas_cancelled || e->type != NODE_OPERATOR)
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        changed |= eval_integral_nodes(c);
    if(isoptype(e, OP_INTEGRAL) && ast_ChildLength(e) == 4 && ast_Compare(ast_ChildGet(e, 2), ast_ChildGet(e, 3))) { /*from a to a, whatever f is*/
        replace_node(e, ast_MakeInt(0));
        return true;
    }
    if(!isoptype(e, OP_INTEGRAL) || ast_ChildGet(e, 1)->type != NODE_SYMBOL || (ast_ChildLength(e) != 2 && ast_ChildLength(e) != 4))
        return changed;
    integ_roots_over_x(ast_ChildGet(e, 0), ast_ChildGet(e, 1)->op.symbol); /*so a 1/x in a root doesn't read as a hole*/
    if(ast_ChildLength(e) == 4 && !integ_defined_between(e)) { /*a hole at an end or inside, or an infinite bound*/
        if((G = integ_improper(e)) == NULL)
            return changed;
        replace_node(e, G);
        return true;
    }
    if(ast_ChildLength(e) == 4 && symmetric_bounds(e) && (G = without_odd_terms(ast_ChildGet(e, 0), ast_ChildGet(e, 1))) != NULL) {
        if(is_ast_int(G, 0)) { /*all of it was odd*/
            ast_Cleanup(G);
            replace_node(e, ast_MakeInt(0));
            return true;
        }
        replace_node(ast_ChildGet(e, 0), G);
        changed = true;
    }
    if(ast_ChildLength(e) == 4 && abs_reciprocal(ast_ChildGet(e, 0), ast_ChildGet(e, 1), ast_ChildGet(e, 2), ast_ChildGet(e, 3)))
        changed = true;
    if(ast_ChildLength(e) == 4 && step_pieces(e)) {
        simplify(e, SIMP_ALL);
        return true;
    }
    if(ast_ChildLength(e) == 4 && (abs_linear(e) || abs_pieces(e))) {
        eval_integral_nodes(e); /*each piece on its own*/
        return true;
    }
    if((F = integ_integral_of(e, NULL)) == NULL)
        return changed;
    if(ast_ChildLength(e) == 4) {
        bool jumps;

        G = ast_Copy(F);
        simplify(G, SIMP_ALL); /*raw F can have tan(atan(x)), a pi/2 + n pi hole to the domain check*/
        jumps = integ_jumps_between(G, ast_ChildGet(e, 1), ast_ChildGet(e, 2), ast_ChildGet(e, 3));
        ast_Cleanup(G);
        if(jumps) {
            ast_Cleanup(F);
            return changed;
        }
    }
    if(ast_ChildLength(e) == 4 && !nodes_within(F, &room)) { /*1/(x^8-3)^2 from 2 to 3 is 117 nodes, F(b) - F(a) took 2 minutes*/
        ast_Cleanup(F);
        return changed;
    }
    if(ast_ChildLength(e) == 4 && (F = integ_between(e, F, NULL)) == NULL)
        return changed;
    simplify(F, SIMP_ALL);
    integ_open_inverse_multiples(F); /*the simplify puts 2 sin(u) cos(u) next to sin(2u)*/
    integ_halve_logs(F);
    replace_node(e, F);
    return true;
}
