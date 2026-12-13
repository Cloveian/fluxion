#include "shared.h"

static int far_left; /*whats left of it*/

/*--- x -> inf ---*/

/*sign of a value with no x in it, 2 when it can't tell (letters, i)*/
int limit_sign_of(pcas_ast_t *v) {
    pcas_ast_t *c, *n;
    int s = 2;

    if(v->type == NODE_NUMBER) /*most of them, no simplify for that*/
        return mp_rat_compare_zero(v->op.num) < 0 ? -1 : mp_rat_compare_zero(v->op.num) > 0;
    if((c = ast_Copy(v)) == NULL)
        return 2;
    simplify(c, SIMP_ALL);
    if(is_ast_int(c, 0))
        s = 0;
    else if((n = approx_number(c)) != NULL) {
        s = mp_rat_compare_zero(n->op.num) < 0 ? -1 : 1;
        ast_Cleanup(n);
    }
    ast_Cleanup(c);
    return s;
}

/*abs(u) from side dir of a is u or -u. how many came off, -1 if a sign can't be told*/
int limit_drop_abs(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a, int dir) {
    pcas_ast_t *c, *u, *v, *d;
    int n = 0, k, sg;

    if(e->type != NODE_OPERATOR)
        return 0;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
        if((k = limit_drop_abs(c, var, a, dir)) < 0)
            return -1;
        n += k;
    }
    if(!isoptype(e, OP_ABS) || !has_symbol(e, var->op.symbol))
        return n;
    u = ast_Copy(ast_ChildGet(e, 0));
    v = u != NULL ? limit_value_at(u, var, a) : NULL;
    sg = v != NULL ? limit_sign_of(v) : 2;
    ast_Cleanup(v);
    if(sg == 0) { /*0 at a, so it goes the way u does*/
        d = slope_of(u, var);
        v = d != NULL ? limit_value_at(d, var, a) : NULL;
        sg = v != NULL ? limit_sign_of(v) : 2;
        if(sg != 2)
            sg *= dir;
        ast_Cleanup(d);
        ast_Cleanup(v);
    }
    if(sg == 0 || sg == 2) {
        ast_Cleanup(u);
        return -1;
    }
    replace_node(e, sg > 0 ? u : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), u));
    return n + 1;
}

/*copy of e with x = at, NULL when out of memory*/
static pcas_ast_t *far_at(pcas_ast_t *e, pcas_ast_t *var, long at) {
    pcas_ast_t *c = ast_Copy(e), *big = ast_MakeInt(at);

    if(c != NULL && big != NULL)
        substitute(c, var, big); /*false for a term with no x in it, 1 in 1 - cos(1/x)*/
    else {
        ast_Cleanup(c);
        c = NULL;
    }
    ast_Cleanup(big);
    return c;
}

/*sign of e at x = at, 2 when unknown. *clean goes false for a sum cancelling to under 1e-5 of its terms, 1/x - sin(1/x) at 10^4 is past a float*/
static int far_sign_at(pcas_ast_t *e, pcas_ast_t *var, long at, bool *clean) {
    pcas_ast_t *c;
    double v, total = 0, size = 0;
    int s = 1, k;
    bool ok;

    if(isoptype(e, OP_ADD)) {
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
            pcas_ast_t *t = far_at(c, var, at);
            ok = t != NULL && approx_double(t, &v);
            ast_Cleanup(t);
            if(!ok)
                return 2;
            total += v;
            size += fabs(v);
        }
        if(total == 0 || fabs(total) <= 1e-5 * size)
            *clean = false;
        return total > 0 ? 1 : total < 0 ? -1 : 0;
    }
    if(isoptype(e, OP_MULT) || isoptype(e, OP_DIV)) {
        for(c = ast_ChildGet(e, 0); c != NULL && s != 0; c = c->next) {
            k = far_sign_at(c, var, at, clean);
            if(k == 2)
                return 2;
            if(isoptype(e, OP_DIV) && c != ast_ChildGet(e, 0) && k == 0)
                return 2;
            s = k == 0 ? 0 : (k < 0 ? -s : s);
        }
        return s;
    }
    c = far_at(e, var, at);
    k = c != NULL ? limit_sign_of(c) : 2;
    ast_Cleanup(c);
    return k;
}

/*the side e is on once x is big, x = 10^4, lower while a sum in it cancels too much. which way a piece comes in to 0, -1/x from below*/
static int sign_far(pcas_ast_t *e, pcas_ast_t *var) {
    static const long at[] = { 10000, 3000, 1000, 300, 100, 30, 10 };
    bool clean;
    int i, s, first = 2;

    for(i = 0; i < (int)(sizeof at / sizeof at[0]); i++) {
        clean = true;
        s = far_sign_at(e, var, at[i], &clean);
        if(i == 0)
            first = s;
        if(clean && s != 2)
            return s;
    }
    return first;
}

static int fin(pcas_ast_t **v, pcas_ast_t *e) {
    *v = e;
    return e != NULL ? FAR_FIN : FAR_NONE;
}

/*fin, but asin(2) and (-1)^(1/2) aren't somewhere to head to. takes e*/
static int fin_real(pcas_ast_t **v, pcas_ast_t *e) {
    if(e != NULL && e->type == NODE_OPERATOR && limit_narrow(optype(e)) && !limit_real(e)) {
        ast_Cleanup(e);
        *v = NULL;
        return FAR_NONE;
    }
    return fin(v, e);
}

/*u heads to cv. when that's an edge of where op is real (asin at 1, asec at -1, acosh at 1) it has to come
  from the real side, or there was never anything to take a limit of. l'hopital on x acos((x-3)/(x-1)) at -inf
  never stopped growing*/
static bool from_inside(OperatorType op, pcas_ast_t *u, pcas_ast_t *cv, pcas_ast_t *var) {
    int edge = 0, side, want, s;
    pcas_ast_t *d;

    switch(op) {
    case OP_SIN_INV: case OP_COS_INV: side = -1; break;     /*from inside [-1, 1]*/
    case OP_SEC_INV: case OP_CSC_INV: side = 1; break;      /*from outside*/
    case OP_COSH_INV: side = 0; break;                      /*from above 1*/
    default: return true;
    }
    for(s = -1; s <= 1 && cv != NULL; s += 2) { /*cv can come back as 1/1, sign_of folds it*/
        d = ast_MakeBinary(OP_ADD, ast_Copy(cv), ast_MakeInt(-s));
        if(d != NULL && limit_sign_of(d) == 0)
            edge = s;
        ast_Cleanup(d);
    }
    if(edge == 0)
        return true;
    want = side == 0 ? 1 : side * edge;
    d = ast_MakeBinary(OP_ADD, ast_Copy(u), ast_MakeInt(-edge));
    s = d != NULL ? sign_far(d, var) : 2;
    ast_Cleanup(d);
    return s == want || s == 0 || s == 2;   /*on the edge the whole way, or no telling*/
}

/*inf/inf or 0/0, slope over slope. simplified first, (-1/x^2)/(-1/x^2) is just 1*/
static int lhopital(pcas_ast_t *top, pcas_ast_t *bottom, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *g;
    int out;

    if(tries <= 0)
        return FAR_NONE;
    g = ast_MakeBinary(OP_DIV, slope_of(top, var), slope_of(bottom, var));
    if(g == NULL)
        return FAR_NONE;
    simplify(g, SIMP_ALL);
    out = limit_far(g, var, v, tries - 1);
    ast_Cleanup(g);
    return out;
}

static deg_t deg_make(long n, long d) {
    deg_t r;
    long g = gcd_small(n, d);

    if(g < 1)
        g = 1;
    r.n = n / g;
    r.d = d / g;
    return r;
}

/*<0, 0, >0 like strcmp. d is always > 0*/
static long deg_cmp(deg_t a, deg_t b) {
    return a.n * b.d - b.n * a.d;
}

static bool deg_ok(deg_t a) {
    return a.n <= DEG_MAX && a.n >= -DEG_MAX && a.d <= DEG_MAX;
}

/*a plain number or n/m, as a fraction*/
static bool exponent(pcas_ast_t *e, long *n, long *d) {
    mp_small a, b;
    long p, q, r, s;

    if(e->type == NODE_NUMBER) {
        if(mp_rat_to_ints(e->op.num, &a, &b) != MP_OK || a > DEG_MAX || a < -DEG_MAX || b > DEG_MAX)
            return false;
        *n = a;
        *d = b;
        return true;
    }
    if(!isoptype(e, OP_DIV) || ast_ChildLength(e) != 2 || !exponent(ast_ChildGet(e, 0), &p, &q)
       || !exponent(ast_ChildGet(e, 1), &r, &s) || r == 0)
        return false;
    *n = r < 0 ? -p * s : p * s;
    *d = r < 0 ? -q * r : q * r;
    return *n <= DEG_MAX && *n >= -DEG_MAX && *d <= DEG_MAX;
}

/*sin(x), 3cos(2x), 1+sin(x): x only inside sin / cos, so stuck between two numbers*/
static bool bounded(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *c;

    if(!has_symbol(e, var->op.symbol))
        return false;
    if(isoptype(e, OP_SIN) || isoptype(e, OP_COS))
        return true;
    if(!isoptype(e, OP_MULT) && !isoptype(e, OP_ADD))
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_symbol(c, var->op.symbol) && !bounded(c, var))
            return false;
    return true;
}

/*e as x -> inf grows like lead * x^deg, lead new. false when it can't say: sin(x), e^x, ln(x), a sum whose top terms cancel*/
static bool growth(pcas_ast_t *e, pcas_ast_t *var, deg_t *deg, pcas_ast_t **lead) {
    pcas_ast_t *c, *l;
    deg_t cd;
    long n, d;
    bool skipped = false;

    *lead = NULL;
    deg->n = 0;
    deg->d = 1;
    if(pcas_cancelled)
        return false;
    if(!has_symbol(e, var->op.symbol))
        return (*lead = ast_Copy(e)) != NULL;
    if(e->type == NODE_SYMBOL) {
        deg->n = 1;
        return (*lead = ast_MakeInt(1)) != NULL;
    }

    switch(optype(e)) {
    case OP_MULT: case OP_DIV:
        *lead = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(e, 0); c != NULL && *lead != NULL; c = c->next) {
            if(!growth(c, var, &cd, &l))
                break;
            if(isoptype(e, OP_DIV) && c != ast_ChildGet(e, 0)) {
                cd.n = -cd.n;
                l = ast_MakeBinary(OP_DIV, ast_MakeInt(1), l);
            }
            *deg = deg_make(deg->n * cd.d + cd.n * deg->d, deg->d * cd.d);
            if(!deg_ok(*deg)) {
                ast_Cleanup(l);
                break;
            }
            ast_ChildAppend(*lead, l);
        }
        if(c == NULL && !pcas_cancelled)
            return true;
        break;
    case OP_POW: /*only a number up there, x^(1/2). e^x has no degree*/
        if(!exponent(ast_ChildGet(e, 1), &n, &d) || !growth(ast_ChildGet(e, 0), var, &cd, &l))
            return false;
        *deg = deg_make(cd.n * n, cd.d * d);
        if((d != 1 && limit_sign_of(l) != 1) || !deg_ok(*deg)) { /*sqrt of a top term that goes negative*/
            ast_Cleanup(l);
            return false;
        }
        return (*lead = ast_MakeBinary(OP_POW, l, ast_Copy(ast_ChildGet(e, 1)))) != NULL;
    case OP_ROOT: /*root(n, b)*/
        if(!exponent(ast_ChildGet(e, 0), &n, &d) || d != 1 || n < 1 || !growth(ast_ChildGet(e, 1), var, &cd, &l))
            return false;
        *deg = deg_make(cd.n, cd.d * n);
        if(limit_sign_of(l) != 1 || !deg_ok(*deg)) {
            ast_Cleanup(l);
            return false;
        }
        return (*lead = ast_MakeBinary(OP_ROOT, ast_Copy(ast_ChildGet(e, 0)), l)) != NULL;
    case OP_ABS:
        if(!growth(ast_ChildGet(e, 0), var, deg, &l))
            return false;
        return (*lead = ast_MakeUnary(OP_ABS, l)) != NULL;
    case OP_ADD: /*the leads with the top degree, a higher one starts them over*/
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
            if(bounded(c, var)) { /*2x + sin(x) still grows like 2x*/
                skipped = true;
                continue;
            }
            if(!growth(c, var, &cd, &l))
                break;
            if(*lead == NULL || deg_cmp(cd, *deg) > 0) {
                ast_Cleanup(*lead);
                *lead = ast_MakeOperator(OP_ADD);
                *deg = cd;
            }
            if(deg_cmp(cd, *deg) < 0 || ast_ChildAppend(*lead, l) != E_SUCCESS)
                ast_Cleanup(l);
        }
        if(c == NULL && !pcas_cancelled && *lead != NULL && (!skipped || deg->n > 0) && limit_sign_of(*lead) != 0) /*0 is the top terms cancelling, sqrt(x^2+x) - x*/
            return true;
        break;
    default:
        return false;
    }
    ast_Cleanup(*lead);
    *lead = NULL;
    return false;
}

/*op somewhere in e*/
bool has_operator(pcas_ast_t *e, OperatorType op) {
    pcas_ast_t *c;

    if(e == NULL) /*oom*/
        return false;
    if(isoptype(e, op))
        return true;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(has_operator(c, op))
                return true;
    return false;
}

/*e takes at most *room more nodes, counted down as it goes*/
bool nodes_within(pcas_ast_t *e, int *room) {
    pcas_ast_t *c;

    if(--*room < 0)
        return false;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(!nodes_within(c, room))
                return false;
    return true;
}

/*a root somewhere in e, the conjugate is for those*/
bool limit_has_root(pcas_ast_t *e) {
    pcas_ast_t *c;
    long n, d;

    if(isoptype(e, OP_ROOT) || (isoptype(e, OP_POW) && exponent(ast_ChildGet(e, 1), &n, &d) && d != 1))
        return true;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(limit_has_root(c))
                return true;
    return false;
}

/*top over bottom from their degrees and leads, which it takes over (NULLed when used)*/
static int growth_ratio(deg_t dt, deg_t db, pcas_ast_t **lt, pcas_ast_t **lb, pcas_ast_t **v) {
    long c = deg_cmp(dt, db);
    int s;

    if(c < 0)
        return fin(v, ast_MakeInt(0));
    if(c == 0) {
        s = fin(v, ast_MakeBinary(OP_DIV, *lt, *lb));
        *lt = *lb = NULL;
        return s;
    }
    s = limit_sign_of(*lt) * limit_sign_of(*lb);
    return s == 1 || s == -1 ? s : FAR_NONE;
}

/*a factor of the top with a letter in it and no var, its sign is what stops far_product. numbers aren't picked, l'hopital's *dih*rivatives are full of them and it all runs twice*/
static pcas_ast_t *letter_factor(pcas_ast_t *top, pcas_ast_t *var) {
    pcas_ast_t *c;

    if(!isoptype(top, OP_MULT))
        return NULL;
    for(c = ast_ChildGet(top, 0); c != NULL; c = c->next)
        if(!has_symbol(c, var->op.symbol) && limit_has_letter(c))
            return c;
    return NULL;
}

/*k comes out front, x ln(k)/ln(k+1) is x times the rest. only when the rest ends somewhere*/
static int far_ratio_scaled(pcas_ast_t *top, pcas_ast_t *bottom, pcas_ast_t *k, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *c, *rest, *q, *qv = NULL;
    int out = FAR_NONE;

    if((rest = ast_MakeOperator(OP_MULT)) == NULL)
        return FAR_NONE;
    for(c = ast_ChildGet(top, 0); c != NULL; c = c->next)
        if(c != k)
            ast_ChildAppend(rest, ast_Copy(c));
    if(ast_ChildLength(rest) == 1) { /*same power over same power only matches with the power bare on top*/
        c = ast_Copy(ast_ChildGet(rest, 0));
        ast_Cleanup(rest);
        rest = c;
    }
    q = ast_MakeBinary(OP_DIV, rest, ast_Copy(bottom));
    if(q != NULL && limit_far(q, var, &qv, tries) == FAR_FIN)
        out = fin(v, ast_MakeBinary(OP_MULT, ast_Copy(k), qv));
    else
        ast_Cleanup(qv);
    ast_Cleanup(q);
    return out;
}

/*n!/2^n, n!/n^n have no derivative for l'hopital, so ratio test: g(n+1)/g(n) under 1 is 0, over 1 is up, 1 undecided. g has to be positive at n=10*/
static int far_factorial_ratio(pcas_ast_t *top, pcas_ast_t *bottom, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *g = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom));
    pcas_ast_t *next = ast_Copy(g), *at = ast_Copy(g);
    pcas_ast_t *ten = ast_MakeInt(10), *plus = ast_MakeBinary(OP_ADD, ast_Copy(var), ast_MakeInt(1));
    pcas_ast_t *h = NULL, *r = NULL;
    double a, c;
    int out = FAR_NONE, f;

    if(g != NULL && next != NULL && plus != NULL && ten != NULL && at != NULL && substitute(at, var, ten) && approx_double(at, &a) && a > 0) {
        substitute(next, var, plus);
        h = ast_MakeBinary(OP_DIV, next, ast_Copy(g));
        next = NULL; /*h has it*/
        if(h != NULL) {
            simplify(h, SIMP_ALL);
            f = limit_far(h, var, &r, tries);
            if(f == FAR_UP) {
                out = FAR_UP;
            } else if(f == FAR_FIN && approx_double(r, &c) && c >= 0 && c != 1) {
                if(c > 1)
                    out = FAR_UP;
                else
                    out = fin(v, ast_MakeInt(0));
            }
        }
    }
    ast_Cleanup(g);
    ast_Cleanup(next);
    ast_Cleanup(ten);
    ast_Cleanup(plus);
    ast_Cleanup(h);
    ast_Cleanup(at);
    ast_Cleanup(r);
    return out;
}

/*a^p / b^(p + c) with c a whole number, n^n/(n+1)^(n+1): (a/b)^p / b^c*/
static int far_pow_gap(pcas_ast_t *top, pcas_ast_t *bottom, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *gap = ast_MakeBinary(OP_ADD, ast_Copy(ast_ChildGet(bottom, 1)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(ast_ChildGet(top, 1))));
    pcas_ast_t *q = NULL;
    double c;
    int out = FAR_NONE;

    if(gap != NULL)
        simplify(gap, SIMP_ALL);
    if(gap != NULL && !has_symbol(gap, var->op.symbol) && approx_double(gap, &c) && c == floor(c) && fabs(c) <= 8 && c != 0) {
        q = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(top, 0)), ast_Copy(ast_ChildGet(bottom, 0))), ast_Copy(ast_ChildGet(top, 1))), ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(bottom, 0)), ast_Copy(gap)));
        out = q != NULL ? limit_far(q, var, v, tries) : FAR_NONE;
    }
    ast_Cleanup(gap);
    ast_Cleanup(q);
    return out;
}

/*e^(g(x)) or a^(g(x)) with a over 1 and g growing like a positive power of x: it runs off faster than any power of x does*/
static bool exp_dominates(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *base, *lead = NULL;
    deg_t d;
    double a;
    bool yes = false;

    if(!isoptype(e, OP_POW) || ast_ChildLength(e) != 2)
        return false;
    base = ast_ChildGet(e, 0);
    if(has_symbol(base, var->op.symbol) || !has_symbol(ast_ChildGet(e, 1), var->op.symbol))
        return false;
    if(!(base->type == NODE_SYMBOL && base->op.symbol == SYM_EULER) && !(approx_double(base, &a) && a > 1))
        return false;
    if(growth(ast_ChildGet(e, 1), var, &d, &lead))
        yes = d.n > 0 && limit_sign_of(lead) == 1;
    ast_Cleanup(lead);
    return yes;
}

/*x^a, a not a number or var in it: no l'hopital count to run, the exponential wins whatever a is*/
static bool letter_power(pcas_ast_t *e, pcas_ast_t *var) {
    return isoptype(e, OP_POW) && ast_ChildGet(e, 0)->type == NODE_SYMBOL && ast_ChildGet(e, 0)->op.symbol == var->op.symbol
           && !has_symbol(ast_ChildGet(e, 1), var->op.symbol) && has_other_letter(ast_ChildGet(e, 1), var->op.symbol);
}

/*e^x against x^n, degree 4+ is too many l'hopital rounds and a root only makes more roots*/
static bool exp_vs_power(pcas_ast_t *top, pcas_ast_t *bottom, pcas_ast_t *var) {
    pcas_ast_t *lead = NULL;
    deg_t d;
    bool yes = false;

    if(exp_dominates(bottom, var))
        yes = growth(top, var, &d, &lead);
    else if(exp_dominates(top, var))
        yes = growth(bottom, var, &d, &lead);
    yes = yes && (d.n >= 4 || (d.n > 0 && d.d != 1));
    ast_Cleanup(lead);
    return yes;
}

static int far_ratio(pcas_ast_t *top, pcas_ast_t *bottom, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *t = NULL, *b = NULL, *lt = NULL, *lb = NULL, *k;
    deg_t dt, db;
    int ft, fb, out = FAR_NONE, s, sf;

    *v = NULL;
    if(has_operator(top, OP_FACTORIAL) || has_operator(bottom, OP_FACTORIAL))
        return far_factorial_ratio(top, bottom, var, v, tries);
    if((k = letter_factor(top, var)) != NULL && (out = far_ratio_scaled(top, bottom, k, var, v, tries)) != FAR_NONE)
        return out;
    /*x^(1/3)/(x+1)^(1/3) is (x/(x+1))^(1/3), l'hopital on two roots only makes more roots*/
    if(isoptype(top, OP_POW) && isoptype(bottom, OP_POW) && ast_Compare(ast_ChildGet(top, 1), ast_ChildGet(bottom, 1))) {
        pcas_ast_t *q = ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(top, 0)), ast_Copy(ast_ChildGet(bottom, 0)));

        out = q != NULL ? limit_far_pow(q, ast_ChildGet(top, 1), var, v, tries) : FAR_NONE;
        ast_Cleanup(q);
        return out;
    }
    if(isoptype(top, OP_POW) && isoptype(bottom, OP_POW) && has_symbol(ast_ChildGet(top, 1), var->op.symbol) && (out = far_pow_gap(top, bottom, var, v, tries)) != FAR_NONE)
        return out;
    if(exp_dominates(bottom, var) && letter_power(top, var)) /*x^a/e^x*/
        return fin(v, ast_MakeInt(0));
    if(exp_dominates(top, var) && letter_power(bottom, var)) /*e^x/x^a, x^a is over 0 out there*/
        return FAR_UP;
    ft = limit_far(top, var, &t, tries);
    fb = limit_far(bottom, var, &b, tries);
    if(ft == FAR_NONE || fb == FAR_NONE) { /*(2x + sin(x))/(x - cos(x)), both still grow*/
        if(growth(top, var, &dt, &lt) && growth(bottom, var, &db, &lb) && dt.n > 0 && db.n > 0)
            out = growth_ratio(dt, db, &lt, &lb, v);
    } else if(ft == FAR_FIN && fb == FAR_FIN) {
        s = limit_sign_of(b);
        if(s == 1 || s == -1) {
            out = fin(v, ast_MakeBinary(OP_DIV, t, b));
            t = b = NULL;
        } else if(s == 0) {
            s = limit_sign_of(t);
            if(s == 0) {
                out = lhopital(top, bottom, var, v, tries);
            } else if(s != 2) { /*something over a bottom that dies away, up or down by the side it comes in from*/
                sf = sign_far(bottom, var);
                if(sf == 1 || sf == -1)
                    out = s * sf;
            }
        }
    } else if(ft == FAR_FIN) {
        out = fin(v, ast_MakeInt(0));
    } else if(fb == FAR_FIN) {
        s = limit_sign_of(b);
        if(s == 1 || s == -1)
            out = ft * s;
    } else {
        /*by top terms when both have a degree (polynomials, roots of them), anything else l'hopital*/
        if(growth(top, var, &dt, &lt) && growth(bottom, var, &db, &lb)) {
            out = growth_ratio(dt, db, &lt, &lb, v);
        } else if(exp_dominates(bottom, var) && (ast_Cleanup(lt), growth(top, var, &dt, &lt)) && dt.n >= 0) { /*x^10/e^x, l'hopital would take 10 rounds*/
            out = fin(v, ast_MakeInt(0));
        } else if(exp_dominates(top, var) && (ast_Cleanup(lb), growth(bottom, var, &db, &lb)) && db.n >= 0 && (s = limit_sign_of(lb)) != 0 && s != 2) {
            out = s;
        } else {
            out = lhopital(top, bottom, var, v, tries);
        }
    }
    ast_Cleanup(t);
    ast_Cleanup(b);
    ast_Cleanup(lt);
    ast_Cleanup(lb);
    return out;
}

/*p + q as (p^2 - q^2)/(p - q), sqrt(x^2+x) - x is x/(sqrt(x^2+x) + x)*/
static int far_conjugate(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *p = ast_ChildGet(e, 0), *q = ast_ChildGet(e, 1), *top, *bottom;
    int out = FAR_NONE;

    top = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(p), ast_MakeInt(2)),
        ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, ast_Copy(q), ast_MakeInt(2))));
    bottom = ast_MakeBinary(OP_ADD, ast_Copy(p), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(q)));
    if(top != NULL && bottom != NULL) {
        simplify(top, SIMP_LIGHT); /*sqrt(..)^2 back to what's inside*/
        expand(top, EXP_ALL);
        simplify(top, SIMP_LIGHT | SIMP_LIKE_TERMS); /*x^2+x-x^2 is x*/
        simplify(bottom, SIMP_LIGHT);
        out = far_ratio(top, bottom, var, v, tries - 1);
    }
    ast_Cleanup(top);
    ast_Cleanup(bottom);
    return out;
}

/*ln(a) - ln(b) as ln(a/b), the logs of anything that grows are positive. FAR_NONE for any other shape*/
static int far_logs(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *t, *pos = NULL, *neg = NULL, *q;
    int out;

    if(!isoptype(e, OP_ADD) || ast_ChildLength(e) != 2)
        return FAR_NONE;
    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next) {
        if(isoptype(t, OP_LOG) && pos == NULL)
            pos = t;
        else if(isoptype(t, OP_MULT) && ast_ChildLength(t) == 2 && is_ast_int(ast_ChildGet(t, 0), -1) && isoptype(ast_ChildGet(t, 1), OP_LOG) && neg == NULL)
            neg = ast_ChildGet(t, 1);
        else
            return FAR_NONE;
    }
    if(pos == NULL || neg == NULL || !ast_Compare(ast_ChildGet(pos, 0), ast_ChildGet(neg, 0)))
        return FAR_NONE;
    q = ast_MakeBinary(OP_LOG, ast_Copy(ast_ChildGet(pos, 0)), ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(pos, 1)), ast_Copy(ast_ChildGet(neg, 1))));
    if(q == NULL)
        return FAR_NONE;
    out = limit_far(q, var, v, tries - 1);
    ast_Cleanup(q);
    return out;
}

/*inf - inf. by the top terms if they don't cancel, else the conjugate, else as one fraction, else up over down*/
static int far_gap(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *lead = NULL, *g, *up, *down, *c, *r = NULL;
    deg_t deg;
    int out = FAR_NONE, s, f, room;

    if(tries > 0 && (out = far_logs(e, var, v, tries)) != FAR_NONE) /*before the top terms, ln(2x) - ln(x) has the same ones*/
        return out;
    if(growth(e, var, &deg, &lead)) {
        s = limit_sign_of(lead);
        ast_Cleanup(lead);
        lead = NULL;
        if(s == 1 || s == -1)
            return s;
    }
    if((g = ast_Copy(e)) != NULL) { /*x^2 - (x+1)^2, the top terms are hiding in the square*/
        expand(g, EXP_ALL);
        simplify(g, SIMP_ALL);
        s = !ast_Compare(g, e) && growth(g, var, &deg, &lead) ? limit_sign_of(lead) : FAR_NONE;
        ast_Cleanup(lead);
        ast_Cleanup(g);
        if(s == 1 || s == -1)
            return s;
    }
    if(tries <= 0)
        return FAR_NONE;
    room = CONJUGATE_NODES;
    if(ast_ChildLength(e) == 2 && limit_has_root(e) && nodes_within(e, &room) && (out = far_conjugate(e, var, v, tries)) != FAR_NONE)
        return out;
    if((g = ast_Copy(e)) == NULL)
        return FAR_NONE;
    comdenom(g, true);
    if(isoptype(g, OP_DIV))
        out = far_ratio(ast_ChildGet(g, 0), ast_ChildGet(g, 1), var, v, tries - 1);
    ast_Cleanup(g);
    if(out != FAR_NONE)
        return out;

    /*ln(x) - x: up(1 - down/up), it's the 1 - down/up that says which wins*/
    up = ast_MakeOperator(OP_ADD);
    down = ast_MakeOperator(OP_ADD);
    for(c = ast_ChildGet(e, 0); c != NULL && up != NULL && down != NULL; c = c->next) {
        f = limit_far(c, var, &r, 0);
        ast_Cleanup(r);
        if(f == FAR_UP)
            ast_ChildAppend(up, ast_Copy(c));
        else if(f == FAR_DOWN)
            ast_ChildAppend(down, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(c)));
    }
    g = ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, down, up)));
    if(g != NULL) {
        simplify(g, SIMP_ALL);
        f = limit_far(g, var, &r, tries - 1);
        s = f == FAR_FIN ? limit_sign_of(r) : f;
        if(s == 1 || s == -1) /*up times something that stays the same side of 0*/
            out = s;
        ast_Cleanup(r);
        ast_Cleanup(g);
    }
    return out;
}

/*x^2 + a x runs off like its top term even with a term under it that has no sign (a is a letter)*/
static int far_top_term(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *lead = NULL;
    deg_t d;
    int s, out = FAR_NONE;

    if(growth(e, var, &d, &lead) && d.n > 0) {
        s = limit_sign_of(lead);
        out = s == 1 ? FAR_UP : s == -1 ? FAR_DOWN : FAR_NONE;
    }
    ast_Cleanup(lead);
    return out;
}

static int far_sum(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *c, *cv, *sum = ast_MakeOperator(OP_ADD);
    bool up = false, down = false, wave = false;
    int f;

    if(sum == NULL)
        return FAR_NONE;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
        f = limit_far(c, var, &cv, tries);
        if(f == FAR_NONE && bounded(c, var)) { /*x + sin(x), the wave never settles but x runs off past it*/
            wave = true;
            continue;
        }
        if(f == FAR_NONE) {
            ast_Cleanup(sum);
            return far_top_term(e, var);
        }
        if(f == FAR_FIN)
            ast_ChildAppend(sum, cv);
        up |= f == FAR_UP;
        down |= f == FAR_DOWN;
    }
    if(wave && (up == down)) { /*nothing runs off, or both ways: no telling*/
        ast_Cleanup(sum);
        return FAR_NONE;
    }
    if(up || down) {
        ast_Cleanup(sum);
        return up && down ? far_gap(e, var, v, tries) : up ? FAR_UP : FAR_DOWN;
    }
    return fin(v, sum);
}

/*0 * inf: rest over 1/zero (x e^-x), or zero over 1/rest (x sin(1/x))*/
static int far_zero_inf(pcas_ast_t *e, pcas_ast_t *zero, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *rest = ast_Copy(e), *inv;
    unsigned i;
    int out = FAR_NONE, k;

    if(rest == NULL || tries <= 0) {
        ast_Cleanup(rest);
        return FAR_NONE;
    }
    for(i = 0; ast_ChildGet(e, i) != zero; i++)
        ;
    ast_Cleanup(ast_ChildRemoveIndex(rest, i));
    for(k = 0; k < 2 && out == FAR_NONE && !pcas_cancelled; k++) {
        inv = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(k == 0 ? zero : rest));
        if(inv == NULL)
            break;
        simplify(inv, SIMP_ALL);
        out = far_ratio(k == 0 ? rest : zero, inv, var, v, tries - 1);
        ast_Cleanup(inv);
    }
    ast_Cleanup(rest);
    return out;
}

/*a x ln(1+1/x): a letter has no sign for 0 * inf, so the rest gets its own limit and the letters multiply it*/
static int far_scaled_product(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *k = ast_MakeOperator(OP_MULT), *rest = ast_MakeOperator(OP_MULT), *c, *rv = NULL;
    int f = FAR_NONE;

    if(k != NULL && rest != NULL && tries > 0) {
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            ast_ChildAppend(has_symbol(c, var->op.symbol) ? rest : k, ast_Copy(c));
        if(ast_ChildGet(k, 0) != NULL && ast_ChildGet(rest, 0) != NULL) {
            simplify(rest, SIMP_ALL);
            f = limit_far(rest, var, &rv, tries - 1);
        }
    }
    if(f == FAR_FIN) {
        ast_Cleanup(rest);
        return fin(v, ast_MakeBinary(OP_MULT, k, rv));
    }
    ast_Cleanup(k);
    ast_Cleanup(rest);
    return FAR_NONE;
}

static int far_product(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *c, *cv, *prod = ast_MakeOperator(OP_MULT), *zero = NULL;
    bool inf = false, unsure = false;
    int sign = 1, f, s;

    if(prod == NULL)
        return FAR_NONE;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
        f = limit_far(c, var, &cv, tries);
        if(f == FAR_NONE) {
            ast_Cleanup(prod);
            return FAR_NONE;
        }
        if(f != FAR_FIN) {
            inf = true;
            sign *= f;
            continue;
        }
        s = limit_sign_of(cv);
        if(s == 0 && zero == NULL)
            zero = c;
        unsure |= s == 2;
        sign *= s == 2 ? 1 : s;
        ast_ChildAppend(prod, cv);
    }
    if(!inf)
        return fin(v, prod);
    ast_Cleanup(prod);
    if(zero != NULL) {
        f = unsure ? far_scaled_product(e, var, v, tries) : FAR_NONE;
        return f != FAR_NONE ? f : far_zero_inf(e, zero, var, v, tries);
    }
    return unsure ? FAR_NONE : sign;
}

int limit_far_pow(pcas_ast_t *base, pcas_ast_t *ex, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *b = NULL, *x = NULL, *g;
    int fb, fx, out = FAR_NONE, s;
    mp_small n, den;

    if(has_symbol(base, var->op.symbol) && has_symbol(ex, var->op.symbol)) {
        /*x^(1/x), (1+1/x)^x as e^(ex ln(base))*/
        g = ast_MakeBinary(OP_MULT, ast_Copy(ex), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(base)));
        if(g == NULL)
            return FAR_NONE;
        simplify(g, SIMP_ALL);
        fx = limit_far(g, var, &x, tries);
        ast_Cleanup(g);
        if(fx == FAR_FIN)
            return fin(v, ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), x));
        return fx == FAR_DOWN ? fin(v, ast_MakeInt(0)) : fx;
    }

    fb = limit_far(base, var, &b, tries);
    fx = limit_far(ex, var, &x, tries);
    if(fb == FAR_NONE || fx == FAR_NONE) {
    } else if(fx == FAR_FIN) { /*x only in the base*/
        fold_number_divs(x);   /*the light simplify leaves 1/3 as a / to read the bottom off*/
        s = limit_sign_of(x);
        if(fb == FAR_FIN) {
            if(limit_sign_of(b) == 0 && s == 1 && x->type == NODE_NUMBER && mp_int_is_even(mp_rat_denom_ref(x->op.num))
               && sign_far(base, var) == -1) {
                /*sqrt(u) with u -> 0 from below, from_inside's edge for roots*/
            } else if(limit_sign_of(b) != 0 || s == 1) { /*no 0^-1*/
                out = fin_real(v, ast_MakeBinary(OP_POW, b, x));
                b = x = NULL;
            }
        } else if(s == 0) {
            out = fin(v, ast_MakeInt(1));
        } else if(s == -1) {
            out = fin(v, ast_MakeInt(0));
        } else if(s == 1 && fb == FAR_UP) {
            out = FAR_UP;
        } else if(s == 1 && x->type == NODE_NUMBER && mp_rat_to_ints(x->op.num, &n, &den) == MP_OK && den % 2 == 1) {
            out = n % 2 == 0 ? FAR_UP : FAR_DOWN; /*(-inf)^3, (-inf)^(1/3) too. an even bottom isn't real*/
        }
    } else if(limit_sign_of(b) == 1) { /*x only in the power, 2^x*/
        g = ast_MakeBinary(OP_ADD, ast_Copy(b), ast_MakeInt(-1));
        s = g != NULL ? limit_sign_of(g) : 2;
        ast_Cleanup(g);
        if(s == 0)
            out = fin(v, ast_MakeInt(1));
        else if(s == 1 || s == -1)
            out = s * fx == 1 ? FAR_UP : fin(v, ast_MakeInt(0));
    }
    ast_Cleanup(b);
    ast_Cleanup(x);
    return out;
}

/*tan, sec, cot or csc of u -> cv at a pole, up or down by the side u comes in from. FAR_NONE when a sign can't be told*/
static int far_pole(OperatorType op, pcas_ast_t *u, pcas_ast_t *cv, pcas_ast_t *var) {
    pcas_ast_t *slope, *off;
    int sd = 1, sa; /*tan and cot have their slope as their top too, it squares away*/

    if(op == OP_SEC || op == OP_CSC) {
        slope = ast_MakeUnary(op == OP_SEC ? OP_SIN : OP_COS, ast_Copy(cv)); /*the bottom is about slope * (u - cv)*/
        sd = slope != NULL ? limit_sign_of(slope) : 2;
        ast_Cleanup(slope);
    }
    off = ast_MakeBinary(OP_ADD, ast_Copy(u), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(cv)));
    sa = off != NULL ? sign_far(off, var) : 2;
    ast_Cleanup(off);
    if(sd == 0 || sd == 2 || sa == 0 || sa == 2)
        return FAR_NONE;
    return (op == OP_TAN || op == OP_SEC ? -sd : sd) * sa; /*cos goes down where sin is up*/
}

/*e as var -> inf. tries is what's left for l'hopital and the rewrites*/
int limit_far(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *c, *cv, *g;
    int f, out;

    *v = NULL;
    if(e == NULL || pcas_cancelled || far_left == 0)
        return FAR_NONE;
    far_left--;
    if(!has_symbol(e, var->op.symbol))
        return fin(v, ast_Copy(e));
    if(e->type == NODE_SYMBOL)
        return FAR_UP;

    switch(optype(e)) {
    case OP_ADD:  return far_sum(e, var, v, tries);
    case OP_MULT: return far_product(e, var, v, tries);
    case OP_DIV:  return far_ratio(ast_ChildGet(e, 0), ast_ChildGet(e, 1), var, v, tries);
    case OP_POW:  return limit_far_pow(ast_ChildGet(e, 0), ast_ChildGet(e, 1), var, v, tries);
    case OP_ROOT: /*sqrt(x) as x^(1/2)*/
        g = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(e, 0)));
        out = g != NULL ? limit_far_pow(ast_ChildGet(e, 1), g, var, v, tries) : FAR_NONE;
        ast_Cleanup(g);
        return out;
    case OP_LOG:
        if(has_symbol(ast_ChildGet(e, 0), var->op.symbol))
            return FAR_NONE;
        f = limit_far(ast_ChildGet(e, 1), var, &cv, tries);
        out = f == FAR_FIN ? limit_sign_of(cv) : 2;
        if(out == 1)
            return fin(v, ast_MakeBinary(OP_LOG, ast_Copy(ast_ChildGet(e, 0)), cv));
        ast_Cleanup(cv);
        if((f != FAR_UP && out != 0) || (out == 0 && sign_far(ast_ChildGet(e, 1), var) != 1)) /*to 0 from above, from below isn't real*/
            return FAR_NONE;
        g = ast_MakeBinary(OP_ADD, ast_Copy(ast_ChildGet(e, 0)), ast_MakeInt(-1)); /*a base under 1 heads the other way*/
        f = f == FAR_UP ? 1 : -1;
        out = g != NULL ? limit_sign_of(g) : 2;
        ast_Cleanup(g);
        return out == 1 || out == -1 ? out * f : FAR_NONE;
    case OP_TAN_INV: case OP_COT_INV: case OP_SEC_INV: case OP_CSC_INV:
        f = limit_far(ast_ChildGet(e, 0), var, &cv, tries);
        if(f == FAR_FIN && !from_inside(optype(e), ast_ChildGet(e, 0), cv, var)) {
            ast_Cleanup(cv);
            return FAR_NONE;
        }
        if(f == FAR_FIN)
            return fin_real(v, ast_MakeUnary(optype(e), cv));
        if(f == FAR_NONE)
            return FAR_NONE;
        if(optype(e) == OP_TAN_INV)
            return fin(v, ast_MakeBinary(OP_MULT, ast_MakeInt(f), ast_MakeBinary(OP_DIV, ast_MakeSymbol(SYM_PI), ast_MakeInt(2))));
        if(optype(e) == OP_SEC_INV)
            return fin(v, ast_MakeBinary(OP_DIV, ast_MakeSymbol(SYM_PI), ast_MakeInt(2)));
        return fin(v, optype(e) == OP_COT_INV && f == FAR_DOWN ? ast_MakeSymbol(SYM_PI) : ast_MakeInt(0)); /*cot^-1 is 0 to pi like the nspire*/
    case OP_SINH: case OP_COSH: case OP_TANH:
        f = limit_far(ast_ChildGet(e, 0), var, &cv, tries);
        if(f == FAR_FIN)
            return fin_real(v, ast_MakeUnary(optype(e), cv));
        if(f == FAR_NONE)
            return FAR_NONE;
        if(optype(e) == OP_TANH)
            return fin(v, ast_MakeInt(f == FAR_UP ? 1 : -1));
        return optype(e) == OP_COSH ? FAR_UP : f; /*sinh follows the sign, cosh is up both ways*/
    case OP_ABS:
        f = limit_far(ast_ChildGet(e, 0), var, &cv, tries);
        if(f == FAR_FIN)
            return fin(v, ast_MakeUnary(OP_ABS, cv));
        return f == FAR_NONE ? FAR_NONE : FAR_UP;
    default: /*sin, cos, ... of something that settles. sin(x) doesn't*/
        g = ast_MakeOperator(optype(e));
        for(c = ast_ChildGet(e, 0); c != NULL && g != NULL; c = c->next) {
            if(limit_far(c, var, &cv, tries) != FAR_FIN) {
                ast_Cleanup(g);
                return FAR_NONE;
            }
            ast_ChildAppend(g, cv);
        }
        if(g != NULL && (optype(e) == OP_TAN || optype(e) == OP_SEC || optype(e) == OP_COT || optype(e) == OP_CSC)) { /*tan(pi/2) isn't one*/
            c = ast_MakeUnary(optype(e) == OP_TAN || optype(e) == OP_SEC ? OP_COS : OP_SIN, ast_Copy(ast_ChildGet(g, 0)));
            f = c != NULL ? limit_sign_of(c) : 0;
            ast_Cleanup(c);
            if(f == 0) { /*a pole, up or down*/
                out = far_pole(optype(e), ast_ChildGet(e, 0), ast_ChildGet(g, 0), var);
                ast_Cleanup(g);
                return out;
            }
        }
        if(g != NULL && !from_inside(optype(e), ast_ChildGet(e, 0), ast_ChildGet(g, 0), var)) {
            ast_Cleanup(g);
            return FAR_NONE;
        }
        return fin_real(v, g);
    }
}

/*lim at inf or -inf, new. an infinate one only for root*/
pcas_ast_t *limit_limit_far(pcas_ast_t *f, pcas_ast_t *var, int side, bool root) {
    pcas_ast_t *g = ast_Copy(f), *v = NULL;
    int out, outer, room;

    if(g == NULL)
        return NULL;
    if(side < 0) { /*-inf is inf with x turned around*/
        pcas_ast_t *neg = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(var));

        if(neg != NULL)
            substitute(g, var, neg);
        ast_Cleanup(neg);
    }
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS); /*the full one spreads (3x^2+x)/(2x^2-5) into two fractions first, for nothing*/
    room = FAR_NODES;
    if(!nodes_within(g, &room)) {
        ast_Cleanup(g);
        return NULL;
    }
    outer = far_left; /*a limit inside a limit keeps its own*/
    far_left = FAR_CALLS;
    out = limit_far(g, var, &v, TRIES_MAX);
    far_left = outer;
    ast_Cleanup(g);
    if(pcas_cancelled) {
        ast_Cleanup(v);
        return NULL;
    }
    if(out == FAR_FIN) {
        simplify(v, SIMP_ALL);
        return v;
    }
    if(out == FAR_NONE || !root)
        return NULL;
    v = ast_MakeSymbol(SYM_INF);
    return out == FAR_UP ? v : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), v);
}

/*each term of p over x^n, tidied: 3x^2/x^2 is 3, x/x^2 is 1/x. new*/
pcas_ast_t *limit_spread(pcas_ast_t *p, pcas_ast_t *var, int n) {
    pcas_ast_t *e = ast_Copy(p), *out, *c, *t;

    if(e == NULL)
        return NULL;
    out = ast_MakeOperator(OP_ADD);
    expand(e, EXP_ALL);
    simplify(e, SIMP_LIGHT | SIMP_LIKE_TERMS);
    for(c = isoptype(e, OP_ADD) ? ast_ChildGet(e, 0) : e; c != NULL && out != NULL; c = c == e ? NULL : c->next) {
        t = ast_MakeBinary(OP_DIV, ast_Copy(c), ast_MakeBinary(OP_POW, ast_Copy(var), ast_MakeInt(n)));
        simplify(t, SIMP_LIGHT);
        ast_ChildAppend(out, t);
    }
    ast_Cleanup(e);
    return out;
}

/*the paper way for a polynomial over a polynomial at inf: top and bottom over the bottom's top power. the new line, or l when it isn't one of those*/
step_t *limit_over_power(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *g;
    int n;

    if(s == NULL || !isoptype(f, OP_DIV) || (n = poly_degree(ast_ChildGet(f, 1), var->op.symbol, NULL)) < 1
       || poly_degree(ast_ChildGet(f, 0), var->op.symbol, NULL) < 0)
        return l;
    g = ast_MakeBinary(OP_DIV, limit_spread(ast_ChildGet(f, 0), var, n), limit_spread(ast_ChildGet(f, 1), var, n));
    l = limit_step(s, l, "f/g = (f/x^n)/(g/x^n)", lim(g, var, a, 0));
    ast_Cleanup(g);
    return l;
}

/*the power of var a term grows like, root(2, x^2+x) is 1. -1 when it's not a polynomal or a root of one*/
int limit_term_degree(pcas_ast_t *t, pcas_ast_t *var) {
    pcas_ast_t *c;
    int d, sum = 0;
    long n, dn;
    double k;

    if(isoptype(t, OP_ROOT)) {
        d = poly_degree(ast_ChildGet(t, 1), var->op.symbol, NULL);
        if(d < 0 || !approx_double(ast_ChildGet(t, 0), &k) || k < 1 || d % (int)k != 0)
            return -1;
        return d / (int)k;
    }
    if(isoptype(t, OP_POW) && exponent(ast_ChildGet(t, 1), &n, &dn) && dn != 1) { /*sqrt written as a power of 1/2*/
        d = poly_degree(ast_ChildGet(t, 0), var->op.symbol, NULL);
        return n == 1 && d >= 0 && d % dn == 0 ? (int)(d / dn) : -1;
    }
    if(isoptype(t, OP_MULT)) {
        for(c = ast_ChildGet(t, 0); c != NULL; c = c->next) {
            if((d = limit_term_degree(c, var)) < 0)
                return -1;
            sum += d;
        }
        return sum;
    }
    return poly_degree(t, var->op.symbol, NULL);
}

/*t over var^m, a root takes it under the radical as var^(m k). new*/
pcas_ast_t *limit_term_over(pcas_ast_t *t, pcas_ast_t *var, int m) {
    pcas_ast_t *c, *out;
    long n, dn;
    double k;

    if(isoptype(t, OP_ROOT) && approx_double(ast_ChildGet(t, 0), &k))
        return ast_MakeBinary(OP_ROOT, ast_Copy(ast_ChildGet(t, 0)), limit_spread(ast_ChildGet(t, 1), var, m * (int)k));
    if(isoptype(t, OP_POW) && exponent(ast_ChildGet(t, 1), &n, &dn) && dn != 1)
        return ast_MakeBinary(OP_POW, limit_spread(ast_ChildGet(t, 0), var, m * (int)dn), ast_Copy(ast_ChildGet(t, 1)));
    if(isoptype(t, OP_MULT) && limit_has_root(t)) {
        out = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(t, 0); c != NULL; c = c->next)
            ast_ChildAppend(out, limit_has_root(c) ? limit_term_over(c, var, m) : ast_Copy(c));
        return out;
    }
    out = ast_MakeBinary(OP_DIV, ast_Copy(t), ast_MakeBinary(OP_POW, ast_Copy(var), ast_MakeInt(m)));
    simplify(out, SIMP_LIGHT);
    return out;
}

/*inf/inf at inf by l'Hopital, as many times as both stay infinite. x/e^x is 1/e^x. the new line, or l when it isn't that shape*/
step_t *limit_inf_lhopital(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *g, *next, *r;
    int rounds, kt, kb;

    if(s == NULL || (g = ast_Copy(f)) == NULL)
        return l;
    simplify(g, SIMP_LIGHT); /*x e^(-x) is x/e^x*/
    fractions_to_bars(g); /*(1/3)e^x/x^2 is a top and a bottom*/
    if(isoptype(g, OP_DIV) && exp_vs_power(ast_ChildGet(g, 0), ast_ChildGet(g, 1), var)) {
        steps_rule(l, "e^x beats x^n");
        ast_Cleanup(g);
        return l;
    }
    for(rounds = 0; rounds < 4 && isoptype(g, OP_DIV) && !pcas_cancelled; rounds++) {
        r = NULL;
        far_left = FAR_CALLS;
        kt = limit_far(ast_ChildGet(g, 0), var, &r, 2);
        ast_Cleanup(r);
        r = NULL;
        far_left = FAR_CALLS;
        kb = limit_far(ast_ChildGet(g, 1), var, &r, 2);
        ast_Cleanup(r);
        if((kt != FAR_UP && kt != FAR_DOWN) || (kb != FAR_UP && kb != FAR_DOWN))
            break;
        next = ast_MakeBinary(OP_DIV, slope_of(ast_ChildGet(g, 0), var), slope_of(ast_ChildGet(g, 1), var));
        simplify(next, SIMP_ALL);
        ast_Cleanup(g);
        g = next;
        fractions_to_bars(g);
        steps_rule(l, "inf/inf");
        l = limit_step(s, l, "lim f/g = lim f'/g'", lim(g, var, a, 0));
    }
    ast_Cleanup(g);
    return l;
}
