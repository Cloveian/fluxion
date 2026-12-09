/*Fluxion: limits, worked out the way you would on paper. not in upstream PineappleCAS.*/

#include "cas.h"
#include "steps.h"
#include "../parser.h"

#include <math.h>

#define TRIES_MAX 6 /*cancels and l'hopitals before it gives up, (1-cos(x))/x^2 takes 2*/
#define FAR_CALLS 2000 /*far() calls one limit gets, the test limits use 405 at most*/
static int far_left; /*whats left of it*/
#define FAR_NODES 150 /*biggest function it tries, the test ones are 23 nodes and 1/(1+x^4)'s antiderivative 54*/

/*e with var = a and simplified, new. NULL once cancelled or out of memory*/
static pcas_ast_t *value_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *v = ast_Copy(e);

    if(v == NULL)
        return NULL;
    substitute(v, var, a);
    simplify(v, SIMP_ALL);
    if(pcas_cancelled) {
        ast_Cleanup(v);
        return NULL;
    }
    return v;
}

static bool is_int_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a, int n) {
    pcas_ast_t *v = value_at(e, var, a);
    bool is = v != NULL && is_ast_int(v, n);

    ast_Cleanup(v);
    return is;
}

/*a letter left in e, pi e i and inf aren't*/
static bool has_letter(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type == NODE_SYMBOL)
        return sym_is_variable(e->op.symbol);
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(has_letter(c))
                return true;
    return false;
}

/*the ones only real on part of the line. sqrt(-1), ln(-3) and asin(2) aren't numbers*/
static bool narrow(OperatorType op) {
    switch(op) {
    case OP_POW: case OP_ROOT: case OP_LOG: case OP_SIN_INV: case OP_COS_INV:
    case OP_SEC_INV: case OP_CSC_INV: case OP_COSH_INV: case OP_TANH_INV:
        return true;
    default:
        return false;
    }
}

/*v has no letters and no i. sums, products and sin of real things are real, so only the narrow ones get
  looked at, each on its own. a decimal of all of v overlfows on a 1/e^10000 next to them*/
static bool real_node(pcas_ast_t *v) {
    pcas_ast_t *c, *b = NULL, *p = NULL;
    double d;

    if(v->type != NODE_OPERATOR)
        return true;
    for(c = ast_ChildGet(v, 0); c != NULL; c = c->next)
        if(!real_node(c))
            return false;
    if(!narrow(optype(v)))
        return true;
    if(isoptype(v, OP_POW)) {
        b = ast_ChildGet(v, 0);
        p = ast_ChildGet(v, 1);
    } else if(isoptype(v, OP_ROOT)) {
        b = ast_ChildGet(v, 1);
        p = ast_ChildGet(v, 0);
    }
    /*e^10000 is real, its decimal just overflows*/
    if(b != NULL && b->type == NODE_SYMBOL && (b->op.symbol == SYM_EULER || b->op.symbol == SYM_PI))
        return true;
    /*a number to a number's power goes by the base's sign and the power's bottom. as a decimal (-1)^(1/2) took 7 s on the calc*/
    if(p != NULL)
        fold_number_divs(p);   /*the 1/2 out of the simplify is a /*/
    if(b != NULL && b->type == NODE_NUMBER && p->type == NODE_NUMBER) {
        if(mp_rat_compare_zero(b->op.num) >= 0)
            return true;
        /*x^(a/b) for a power, the n of an nth root*/
        return mp_int_is_odd(isoptype(v, OP_POW) ? mp_rat_denom_ref(p->op.num) : mp_rat_numer_ref(p->op.num));
    }
    return approx_float(v, &d);
}

/*v came out a real number. with a letter still in it there's no telling, so yes*/
static bool real(pcas_ast_t *v) {
    return v != NULL && !has_imaginary_node(v) && (has_letter(v) || real_node(v));
}

/*just the numbers folded, a full simplify of sqrt(-1) takes the long way to i*/
static bool real_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *v = ast_Copy(e);
    bool is;

    if(v != NULL) {
        substitute(v, var, a);
        simplify(v, SIMP_EVAL);
    }
    is = !pcas_cancelled && real(v);
    ast_Cleanup(v);
    return is;
}

/*every piece of e that's only real on part of the line is real at a. the pieces, not all of e, a big e^(1/x)
  next to them overflows as a decimal*/
static bool parts_real_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR || !has_symbol(e, var->op.symbol))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!parts_real_at(c, var, a))
            return false;
    return !narrow(optype(e)) || real_at(e, var, a);
}

/*f is real just to one side of a, dir 1 / -1, a 10^-4 over. for a one-sided limit at a, where it
  being real at a itself doesn't say anything about the side it comes from*/
static bool real_beside(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir) {
    pcas_ast_t *at = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_DIV, ast_MakeInt(dir), ast_MakeInt(10000)));
    bool is = at == NULL || parts_real_at(f, var, at);   /*oom says nothing*/

    ast_Cleanup(at);
    return is;
}

/*a value at var = a on paper: no 0 below, no ln(0) or log base 0 / 1, no 0^0 or 0^-1, no tan(pi/2). on the tree as it is, a
simplify after eats it, 0*e^(1/0) came out 0*/
static bool defined_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *c, *v, *base, *trig;
    bool ok = true;

    if(e == NULL || pcas_cancelled) /*oom, the limit is given up on*/
        return false;
    if(e->type != NODE_OPERATOR)
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!defined_at(c, var, a))
            return false;
    if(!has_symbol(e, var->op.symbol))
        return true;

    switch(optype(e)) {
    case OP_DIV:
        return !is_int_at(ast_ChildGet(e, 1), var, a, 0);
    case OP_LOG:
        base = ast_ChildGet(e, 0);
        if(has_symbol(base, var->op.symbol) && (is_int_at(base, var, a, 0) || is_int_at(base, var, a, 1)))
            return false;
        return !is_int_at(ast_ChildGet(e, 1), var, a, 0) && real_at(e, var, a);
    case OP_POW:
        if(!is_int_at(ast_ChildGet(e, 0), var, a, 0)) { /*a whole power is real anywhere, x^(1/2) isn't*/
            c = ast_ChildGet(e, 1);
            return (c->type == NODE_NUMBER && mp_rat_is_integer(c->op.num)) || real_at(e, var, a);
        }
        v = value_at(ast_ChildGet(e, 1), var, a);
        if(v != NULL)
            fold_number_divs(v);   /*simplify leaves the 1/2 of sqrt as a /*/
        ok = v != NULL && v->type == NODE_NUMBER && mp_rat_compare_zero(v->op.num) > 0;
        ast_Cleanup(v);
        return ok;
    case OP_TAN: case OP_SEC: case OP_COT: case OP_CSC:
        trig = ast_MakeUnary(optype(e) == OP_TAN || optype(e) == OP_SEC ? OP_COS : OP_SIN, ast_Copy(ast_ChildGet(e, 0)));
        ok = !is_int_at(trig, var, a, 0);
        ast_Cleanup(trig);
        return ok;
    default:
        return !narrow(optype(e)) || real_at(e, var, a);
    }
}

/*lim of f as var -> a, a line for the steps. new*/
pcas_ast_t *lim(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir) {
    pcas_ast_t *l = ast_MakeOperator(OP_LIMIT);

    if(l == NULL)
        return NULL;
    ast_ChildAppend(l, ast_Copy(f));
    ast_ChildAppend(l, ast_Copy(var));
    ast_ChildAppend(l, ast_Copy(a));
    if(dir != 0)
        ast_ChildAppend(l, ast_MakeInt(dir));
    return l;
}

/*on the way to e, by rule, when there's steps to keep. takes e*/
static step_t *step(steps_t *s, step_t *l, const char *rule, pcas_ast_t *e) {
    if(s == NULL) {
        ast_Cleanup(e);
        return NULL;
    }
    if(rule != NULL)
        steps_rule(l, rule);
    return steps_expr(s, e);
}

/*plugged in: e with a in it as written, then v. hands v back*/
static pcas_ast_t *plug_in(steps_t *s, step_t *l, pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a, pcas_ast_t *v) {
    pcas_ast_t *raw;

    if(s == NULL)
        return v;
    raw = ast_Copy(e);
    if(raw != NULL)
        substitute(raw, var, a);
    l = step(s, l, "x = a", raw);
    step(s, l, NULL, ast_Copy(v));
    return v;
}

/*--- x -> inf ---*/

/*where a piece of f heads as x -> inf. FAR_FIN hands the value back, new*/
#define FAR_FIN  0
#define FAR_UP   1
#define FAR_DOWN (-1)
#define FAR_NONE 2 /*no limit, or none this can find*/

/*sign of a value with no x in it, 2 when it can't tell (letters, i)*/
static int sign_of(pcas_ast_t *v) {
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
static int drop_abs(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a, int dir) {
    pcas_ast_t *c, *u, *v, *d;
    int n = 0, k, sg;

    if(e->type != NODE_OPERATOR)
        return 0;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
        if((k = drop_abs(c, var, a, dir)) < 0)
            return -1;
        n += k;
    }
    if(!isoptype(e, OP_ABS) || !has_symbol(e, var->op.symbol))
        return n;
    u = ast_Copy(ast_ChildGet(e, 0));
    v = u != NULL ? value_at(u, var, a) : NULL;
    sg = v != NULL ? sign_of(v) : 2;
    ast_Cleanup(v);
    if(sg == 0) { /*0 at a, so it goes the way u does*/
        d = slope_of(u, var);
        v = d != NULL ? value_at(d, var, a) : NULL;
        sg = v != NULL ? sign_of(v) : 2;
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

/*the side e is on once x is big, x = 10^4. which way a piece comes in to 0, -1/x from below*/
static int sign_far(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *c = ast_Copy(e), *big = ast_MakeInt(10000);
    int s = 2;

    if(c != NULL && big != NULL && substitute(c, var, big))
        s = sign_of(c);
    ast_Cleanup(c);
    ast_Cleanup(big);
    return s;
}

static int fin(pcas_ast_t **v, pcas_ast_t *e) {
    *v = e;
    return e != NULL ? FAR_FIN : FAR_NONE;
}

/*fin, but asin(2) and (-1)^(1/2) aren't somewhere to head to. takes e*/
static int fin_real(pcas_ast_t **v, pcas_ast_t *e) {
    if(e != NULL && e->type == NODE_OPERATOR && narrow(optype(e)) && !real(e)) {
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
        if(d != NULL && sign_of(d) == 0)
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

static int far(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries);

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
    out = far(g, var, v, tries - 1);
    ast_Cleanup(g);
    return out;
}

#define DEG_MAX 10000L /*n and d stay under it, so n*d < 10^8 fits the CE's 32 bit long*/

/*a degree n/d. sqrt(x^2+x) grows like x^1, sqrt(x) like x^(1/2)*/
typedef struct {
    long n, d;
} deg_t;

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
        if((d != 1 && sign_of(l) != 1) || !deg_ok(*deg)) { /*sqrt of a top term that goes negative*/
            ast_Cleanup(l);
            return false;
        }
        return (*lead = ast_MakeBinary(OP_POW, l, ast_Copy(ast_ChildGet(e, 1)))) != NULL;
    case OP_ROOT: /*root(n, b)*/
        if(!exponent(ast_ChildGet(e, 0), &n, &d) || d != 1 || n < 1 || !growth(ast_ChildGet(e, 1), var, &cd, &l))
            return false;
        *deg = deg_make(cd.n, cd.d * n);
        if(sign_of(l) != 1 || !deg_ok(*deg)) {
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
        if(c == NULL && !pcas_cancelled && *lead != NULL && (!skipped || deg->n > 0) && sign_of(*lead) != 0) /*0 is the top terms cancelling, sqrt(x^2+x) - x*/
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

    if(isoptype(e, op))
        return true;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(has_operator(c, op))
                return true;
    return false;
}

/*e takes at most *room more nodes, counted down as it goes*/
static bool within(pcas_ast_t *e, int *room) {
    pcas_ast_t *c;

    if(--*room < 0)
        return false;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(!within(c, room))
                return false;
    return true;
}

#define CONJUGATE_NODES 40 /*conjugates that work are 17 nodes at most, a 150 node one squares into thousands of terms*/

/*a root somewhere in e, the conjugate is for those*/
static bool has_root(pcas_ast_t *e) {
    pcas_ast_t *c;
    long n, d;

    if(isoptype(e, OP_ROOT) || (isoptype(e, OP_POW) && exponent(ast_ChildGet(e, 1), &n, &d) && d != 1))
        return true;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(has_root(c))
                return true;
    return false;
}

static int far_pow(pcas_ast_t *base, pcas_ast_t *ex, pcas_ast_t *var, pcas_ast_t **v, int tries);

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
    s = sign_of(*lt) * sign_of(*lb);
    return s == 1 || s == -1 ? s : FAR_NONE;
}

/*a factor of the top with a letter in it and no var, its sign is what stops far_product. numbers aren't picked, l'hopital's *dih*rivatives are full of them and it all runs twice*/
static pcas_ast_t *letter_factor(pcas_ast_t *top, pcas_ast_t *var) {
    pcas_ast_t *c;

    if(!isoptype(top, OP_MULT))
        return NULL;
    for(c = ast_ChildGet(top, 0); c != NULL; c = c->next)
        if(!has_symbol(c, var->op.symbol) && has_letter(c))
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
    if(q != NULL && far(q, var, &qv, tries) == FAR_FIN)
        out = fin(v, ast_MakeBinary(OP_MULT, ast_Copy(k), qv));
    else
        ast_Cleanup(qv);
    ast_Cleanup(q);
    return out;
}

static int far_ratio(pcas_ast_t *top, pcas_ast_t *bottom, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *t = NULL, *b = NULL, *lt = NULL, *lb = NULL, *k;
    deg_t dt, db;
    int ft, fb, out = FAR_NONE, s, sf;

    *v = NULL;
    if((k = letter_factor(top, var)) != NULL && (out = far_ratio_scaled(top, bottom, k, var, v, tries)) != FAR_NONE)
        return out;
    /*x^(1/3)/(x+1)^(1/3) is (x/(x+1))^(1/3), l'hopital on two roots only makes more roots*/
    if(isoptype(top, OP_POW) && isoptype(bottom, OP_POW) && ast_Compare(ast_ChildGet(top, 1), ast_ChildGet(bottom, 1))) {
        pcas_ast_t *q = ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(top, 0)), ast_Copy(ast_ChildGet(bottom, 0)));

        out = q != NULL ? far_pow(q, ast_ChildGet(top, 1), var, v, tries) : FAR_NONE;
        ast_Cleanup(q);
        return out;
    }
    ft = far(top, var, &t, tries);
    fb = far(bottom, var, &b, tries);
    if(ft == FAR_NONE || fb == FAR_NONE) { /*(2x + sin(x))/(x - cos(x)), both still grow*/
        if(growth(top, var, &dt, &lt) && growth(bottom, var, &db, &lb) && dt.n > 0 && db.n > 0)
            out = growth_ratio(dt, db, &lt, &lb, v);
    } else if(ft == FAR_FIN && fb == FAR_FIN) {
        s = sign_of(b);
        if(s == 1 || s == -1) {
            out = fin(v, ast_MakeBinary(OP_DIV, t, b));
            t = b = NULL;
        } else if(s == 0) {
            s = sign_of(t);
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
        s = sign_of(b);
        if(s == 1 || s == -1)
            out = ft * s;
    } else {
        /*by top terms when both have a degree (polynomials, roots of them), anything else l'hopital*/
        if(growth(top, var, &dt, &lt) && growth(bottom, var, &db, &lb)) {
            out = growth_ratio(dt, db, &lt, &lb, v);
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
    out = far(q, var, v, tries - 1);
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
        s = sign_of(lead);
        ast_Cleanup(lead);
        lead = NULL;
        if(s == 1 || s == -1)
            return s;
    }
    if((g = ast_Copy(e)) != NULL) { /*x^2 - (x+1)^2, the top terms are hiding in the square*/
        expand(g, EXP_ALL);
        simplify(g, SIMP_ALL);
        s = !ast_Compare(g, e) && growth(g, var, &deg, &lead) ? sign_of(lead) : FAR_NONE;
        ast_Cleanup(lead);
        ast_Cleanup(g);
        if(s == 1 || s == -1)
            return s;
    }
    if(tries <= 0)
        return FAR_NONE;
    room = CONJUGATE_NODES;
    if(ast_ChildLength(e) == 2 && has_root(e) && within(e, &room) && (out = far_conjugate(e, var, v, tries)) != FAR_NONE)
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
        f = far(c, var, &r, 0);
        ast_Cleanup(r);
        if(f == FAR_UP)
            ast_ChildAppend(up, ast_Copy(c));
        else if(f == FAR_DOWN)
            ast_ChildAppend(down, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(c)));
    }
    g = ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, down, up)));
    if(g != NULL) {
        simplify(g, SIMP_ALL);
        f = far(g, var, &r, tries - 1);
        s = f == FAR_FIN ? sign_of(r) : f;
        if(s == 1 || s == -1) /*up times something that stays the same side of 0*/
            out = s;
        ast_Cleanup(r);
        ast_Cleanup(g);
    }
    return out;
}

static int far_sum(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *c, *cv, *sum = ast_MakeOperator(OP_ADD);
    bool up = false, down = false;
    int f;

    if(sum == NULL)
        return FAR_NONE;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
        f = far(c, var, &cv, tries);
        if(f == FAR_NONE) {
            ast_Cleanup(sum);
            return FAR_NONE;
        }
        if(f == FAR_FIN)
            ast_ChildAppend(sum, cv);
        up |= f == FAR_UP;
        down |= f == FAR_DOWN;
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

static int far_product(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *c, *cv, *prod = ast_MakeOperator(OP_MULT), *zero = NULL;
    bool inf = false, unsure = false;
    int sign = 1, f, s;

    if(prod == NULL)
        return FAR_NONE;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
        f = far(c, var, &cv, tries);
        if(f == FAR_NONE) {
            ast_Cleanup(prod);
            return FAR_NONE;
        }
        if(f != FAR_FIN) {
            inf = true;
            sign *= f;
            continue;
        }
        s = sign_of(cv);
        if(s == 0 && zero == NULL)
            zero = c;
        unsure |= s == 2;
        sign *= s == 2 ? 1 : s;
        ast_ChildAppend(prod, cv);
    }
    if(!inf)
        return fin(v, prod);
    ast_Cleanup(prod);
    if(zero != NULL)
        return far_zero_inf(e, zero, var, v, tries);
    return unsure ? FAR_NONE : sign;
}

static int far_pow(pcas_ast_t *base, pcas_ast_t *ex, pcas_ast_t *var, pcas_ast_t **v, int tries) {
    pcas_ast_t *b = NULL, *x = NULL, *g;
    int fb, fx, out = FAR_NONE, s;
    mp_small n, den;

    if(has_symbol(base, var->op.symbol) && has_symbol(ex, var->op.symbol)) {
        /*x^(1/x), (1+1/x)^x as e^(ex ln(base))*/
        g = ast_MakeBinary(OP_MULT, ast_Copy(ex), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(base)));
        if(g == NULL)
            return FAR_NONE;
        simplify(g, SIMP_ALL);
        fx = far(g, var, &x, tries);
        ast_Cleanup(g);
        if(fx == FAR_FIN)
            return fin(v, ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), x));
        return fx == FAR_DOWN ? fin(v, ast_MakeInt(0)) : fx;
    }

    fb = far(base, var, &b, tries);
    fx = far(ex, var, &x, tries);
    if(fb == FAR_NONE || fx == FAR_NONE) {
    } else if(fx == FAR_FIN) { /*x only in the base*/
        fold_number_divs(x);   /*the light simplify leaves 1/3 as a / to read the bottom off*/
        s = sign_of(x);
        if(fb == FAR_FIN) {
            if(sign_of(b) == 0 && s == 1 && x->type == NODE_NUMBER && mp_int_is_even(mp_rat_denom_ref(x->op.num))
               && sign_far(base, var) == -1) {
                /*sqrt(u) with u -> 0 from below, from_inside's edge for roots*/
            } else if(sign_of(b) != 0 || s == 1) { /*no 0^-1*/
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
    } else if(sign_of(b) == 1) { /*x only in the power, 2^x*/
        g = ast_MakeBinary(OP_ADD, ast_Copy(b), ast_MakeInt(-1));
        s = g != NULL ? sign_of(g) : 2;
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
        sd = slope != NULL ? sign_of(slope) : 2;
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
static int far(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries) {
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
    case OP_POW:  return far_pow(ast_ChildGet(e, 0), ast_ChildGet(e, 1), var, v, tries);
    case OP_ROOT: /*sqrt(x) as x^(1/2)*/
        g = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(e, 0)));
        out = g != NULL ? far_pow(ast_ChildGet(e, 1), g, var, v, tries) : FAR_NONE;
        ast_Cleanup(g);
        return out;
    case OP_LOG:
        if(has_symbol(ast_ChildGet(e, 0), var->op.symbol))
            return FAR_NONE;
        f = far(ast_ChildGet(e, 1), var, &cv, tries);
        out = f == FAR_FIN ? sign_of(cv) : 2;
        if(out == 1)
            return fin(v, ast_MakeBinary(OP_LOG, ast_Copy(ast_ChildGet(e, 0)), cv));
        ast_Cleanup(cv);
        if((f != FAR_UP && out != 0) || (out == 0 && sign_far(ast_ChildGet(e, 1), var) != 1)) /*to 0 from above, from below isn't real*/
            return FAR_NONE;
        g = ast_MakeBinary(OP_ADD, ast_Copy(ast_ChildGet(e, 0)), ast_MakeInt(-1)); /*a base under 1 heads the other way*/
        f = f == FAR_UP ? 1 : -1;
        out = g != NULL ? sign_of(g) : 2;
        ast_Cleanup(g);
        return out == 1 || out == -1 ? out * f : FAR_NONE;
    case OP_TAN_INV: case OP_COT_INV: case OP_SEC_INV: case OP_CSC_INV:
        f = far(ast_ChildGet(e, 0), var, &cv, tries);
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
        f = far(ast_ChildGet(e, 0), var, &cv, tries);
        if(f == FAR_FIN)
            return fin_real(v, ast_MakeUnary(optype(e), cv));
        if(f == FAR_NONE)
            return FAR_NONE;
        if(optype(e) == OP_TANH)
            return fin(v, ast_MakeInt(f == FAR_UP ? 1 : -1));
        return optype(e) == OP_COSH ? FAR_UP : f; /*sinh follows the sign, cosh is up both ways*/
    case OP_ABS:
        f = far(ast_ChildGet(e, 0), var, &cv, tries);
        if(f == FAR_FIN)
            return fin(v, ast_MakeUnary(OP_ABS, cv));
        return f == FAR_NONE ? FAR_NONE : FAR_UP;
    default: /*sin, cos, ... of something that settles. sin(x) doesn't*/
        g = ast_MakeOperator(optype(e));
        for(c = ast_ChildGet(e, 0); c != NULL && g != NULL; c = c->next) {
            if(far(c, var, &cv, tries) != FAR_FIN) {
                ast_Cleanup(g);
                return FAR_NONE;
            }
            ast_ChildAppend(g, cv);
        }
        if(g != NULL && (optype(e) == OP_TAN || optype(e) == OP_SEC || optype(e) == OP_COT || optype(e) == OP_CSC)) { /*tan(pi/2) isn't one*/
            c = ast_MakeUnary(optype(e) == OP_TAN || optype(e) == OP_SEC ? OP_COS : OP_SIN, ast_Copy(ast_ChildGet(g, 0)));
            f = c != NULL ? sign_of(c) : 0;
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
static pcas_ast_t *limit_far(pcas_ast_t *f, pcas_ast_t *var, int side, bool root) {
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
    if(!within(g, &room)) {
        ast_Cleanup(g);
        return NULL;
    }
    outer = far_left; /*a limit inside a limit keeps its own*/
    far_left = FAR_CALLS;
    out = far(g, var, &v, TRIES_MAX);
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
static pcas_ast_t *spread(pcas_ast_t *p, pcas_ast_t *var, int n) {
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
static step_t *over_power(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *g;
    int n;

    if(s == NULL || !isoptype(f, OP_DIV) || (n = poly_degree(ast_ChildGet(f, 1), var->op.symbol, NULL)) < 1
       || poly_degree(ast_ChildGet(f, 0), var->op.symbol, NULL) < 0)
        return l;
    g = ast_MakeBinary(OP_DIV, spread(ast_ChildGet(f, 0), var, n), spread(ast_ChildGet(f, 1), var, n));
    l = step(s, l, "f/g = (f/x^n)/(g/x^n)", lim(g, var, a, 0));
    ast_Cleanup(g);
    return l;
}

/*the power of var a term grows like, root(2, x^2+x) is 1. -1 when it's not a polynomal or a root of one*/
static int term_degree(pcas_ast_t *t, pcas_ast_t *var) {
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
            if((d = term_degree(c, var)) < 0)
                return -1;
            sum += d;
        }
        return sum;
    }
    return poly_degree(t, var->op.symbol, NULL);
}

/*t over var^m, a root takes it under the radical as var^(m k). new*/
static pcas_ast_t *term_over(pcas_ast_t *t, pcas_ast_t *var, int m) {
    pcas_ast_t *c, *out;
    long n, dn;
    double k;

    if(isoptype(t, OP_ROOT) && approx_double(ast_ChildGet(t, 0), &k))
        return ast_MakeBinary(OP_ROOT, ast_Copy(ast_ChildGet(t, 0)), spread(ast_ChildGet(t, 1), var, m * (int)k));
    if(isoptype(t, OP_POW) && exponent(ast_ChildGet(t, 1), &n, &dn) && dn != 1)
        return ast_MakeBinary(OP_POW, spread(ast_ChildGet(t, 0), var, m * (int)dn), ast_Copy(ast_ChildGet(t, 1)));
    if(isoptype(t, OP_MULT) && has_root(t)) {
        out = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(t, 0); c != NULL; c = c->next)
            ast_ChildAppend(out, has_root(c) ? term_over(c, var, m) : ast_Copy(c));
        return out;
    }
    out = ast_MakeBinary(OP_DIV, ast_Copy(t), ast_MakeBinary(OP_POW, ast_Copy(var), ast_MakeInt(m)));
    simplify(out, SIMP_LIGHT);
    return out;
}

/*root(x^2+x) - x at inf the paper way: times the conjugate over itself, then top and bottom over the bottom's top power. the new line, or l when it isn't that shape*/
static step_t *conjugate_steps(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *p, *q, *top, *bottom, *bot_over, *c;
    int m = 0, d;

    if(s == NULL || inf_sign(a) <= 0 || !isoptype(f, OP_ADD) || ast_ChildLength(f) != 2 || !has_root(f))
        return l;
    p = ast_ChildGet(f, 0);
    q = ast_ChildGet(f, 1);
    if(!has_root(p) || (has_root(q) && isoptype(p, OP_MULT) && is_ast_int(ast_ChildGet(p, 0), -1))) { /*the root that isn't negated goes first*/
        p = ast_ChildGet(f, 1);
        q = ast_ChildGet(f, 0);
    }
    top = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(p), ast_MakeInt(2)),
        ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, ast_Copy(q), ast_MakeInt(2))));
    bottom = ast_MakeBinary(OP_ADD, ast_Copy(p), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(q)));
    simplify(top, SIMP_LIGHT);
    expand(top, EXP_ALL);
    simplify(top, SIMP_LIGHT | SIMP_LIKE_TERMS);
    simplify(bottom, SIMP_LIGHT);
    c = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom));
    l = step(s, l, "(a - b)(a + b) = a^2 - b^2", lim(c, var, a, 0));
    ast_Cleanup(c);
    if(isoptype(bottom, OP_ADD)) {
        for(q = ast_ChildGet(bottom, 0); q != NULL && m >= 0; q = q->next) {
            d = term_degree(q, var);
            m = d < 0 ? -1 : d > m ? d : m;
        }
        if(m >= 1 && poly_degree(top, var->op.symbol, NULL) >= 0) {
            bot_over = ast_MakeOperator(OP_ADD);
            for(q = ast_ChildGet(bottom, 0); q != NULL; q = q->next)
                ast_ChildAppend(bot_over, term_over(q, var, m));
            c = ast_MakeBinary(OP_DIV, spread(top, var, m), bot_over);
            l = step(s, l, "f/g = (f/x^n)/(g/x^n)", lim(c, var, a, 0));
            ast_Cleanup(c);
        }
    }
    ast_Cleanup(top);
    ast_Cleanup(bottom);
    return l;
}

/*inf/inf at inf by l'Hopital, as many times as both stay infinite. x/e^x is 1/e^x. the new line, or l when it isn't that shape*/
static step_t *inf_lhopital(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *g, *next, *r;
    int rounds, kt, kb;

    if(s == NULL || (g = ast_Copy(f)) == NULL)
        return l;
    simplify(g, SIMP_LIGHT); /*x e^(-x) is x/e^x*/
    fractions_to_bars(g); /*(1/3)e^x/x^2 is a top and a bottom*/
    for(rounds = 0; rounds < 4 && isoptype(g, OP_DIV) && !pcas_cancelled; rounds++) {
        r = NULL;
        far_left = FAR_CALLS;
        kt = far(ast_ChildGet(g, 0), var, &r, 2);
        ast_Cleanup(r);
        r = NULL;
        far_left = FAR_CALLS;
        kb = far(ast_ChildGet(g, 1), var, &r, 2);
        ast_Cleanup(r);
        if((kt != FAR_UP && kt != FAR_DOWN) || (kb != FAR_UP && kb != FAR_DOWN))
            break;
        next = ast_MakeBinary(OP_DIV, slope_of(ast_ChildGet(g, 0), var), slope_of(ast_ChildGet(g, 1), var));
        simplify(next, SIMP_ALL);
        ast_Cleanup(g);
        g = next;
        fractions_to_bars(g);
        steps_rule(l, "inf/inf");
        l = step(s, l, "lim f/g = lim f'/g'", lim(g, var, a, 0));
    }
    ast_Cleanup(g);
    return l;
}

/*from one side, dir 1 the right and -1 the left: f(a + dir/x) as x -> inf. e^(1/x) at 0 is inf from the right, 0 from the left*/
static pcas_ast_t *one_side(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, bool root) {
    pcas_ast_t *g = ast_Copy(f), *to, *out = NULL;

    to = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_DIV, ast_MakeInt(dir), ast_Copy(var)));
    if(g != NULL && to != NULL && substitute(g, var, to)) {
        simplify(g, SIMP_ALL); /*1/(1/x) is x, limit_far only does the light one*/
        out = limit_far(g, var, 1, root);
    }
    ast_Cleanup(g);
    ast_Cleanup(to);
    return out;
}

/*two ends that are provably not the same place: inf against -inf or a number, two numbers that aren't equal*/
static bool ends_differ(pcas_ast_t *p, pcas_ast_t *q) {
    pcas_ast_t *d;
    int s;

    if(inf_sign(p) != 0 || inf_sign(q) != 0)
        return inf_sign(p) != inf_sign(q);
    d = ast_MakeBinary(OP_ADD, ast_Copy(p), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(q)));
    s = d != NULL ? sign_of(d) : 2;
    ast_Cleanup(d);
    return s == 1 || s == -1;
}

/*when the usual way finds nothing: the side asked for, or both sides when they agree (1/x^2 at 0), dne when they don't. l the line to put the rule on*/
static pcas_ast_t *sides(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, bool root, steps_t *s, step_t *l) {
    pcas_ast_t *r, *left = NULL;

    if(pcas_cancelled || (r = one_side(f, var, a, dir != 0 ? dir : 1, root)) == NULL)
        return NULL;
    if(dir == 0 && ((left = one_side(f, var, a, -1, root)) == NULL || !ast_Compare(r, left))) {
        if(left != NULL && root && ends_differ(r, left)) { /*not when it's a piece of something bigger, a dne can't go in a sum*/
            l = step(s, l, "x -> a+", r);
            l = step(s, l, "x -> a-", left);
            r = ast_MakeSymbol(SYM_DNE);
            step(s, l, "L- != L+", ast_Copy(r));
            return r;
        }
        ast_Cleanup(r);
        ast_Cleanup(left);
        return NULL;
    }
    ast_Cleanup(left);
    step(s, l, dir > 0 ? "x -> a+" : dir < 0 ? "x -> a-" : "x -> a", ast_Copy(r));
    return r;
}

/*sec, csc and cot as sin and cos in place (tan too if asked, only wanted where f has no value), true if any changed*/
static bool to_sincos(pcas_ast_t *e, bool tan) {
    pcas_ast_t *c, *u, *n;
    bool changed = false;

    if(e->type != NODE_OPERATOR)
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        changed |= to_sincos(c, tan);
    if(!isoptype(e, OP_SEC) && !isoptype(e, OP_CSC) && !isoptype(e, OP_COT) && !(tan && isoptype(e, OP_TAN)))
        return changed;
    u = ast_Copy(ast_ChildGet(e, 0));
    if(isoptype(e, OP_TAN) || isoptype(e, OP_COT))
        n = ast_MakeBinary(OP_DIV, ast_MakeUnary(isoptype(e, OP_TAN) ? OP_SIN : OP_COS, u),
                           ast_MakeUnary(isoptype(e, OP_TAN) ? OP_COS : OP_SIN, ast_Copy(u)));
    else
        n = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeUnary(isoptype(e, OP_SEC) ? OP_COS : OP_SIN, u));
    if(n == NULL)
        return changed;
    replace_node(e, n);
    return true;
}

static pcas_ast_t *limit_of(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, steps_t *s, bool root, int dir);

/*cos(3x) times a number plus a number: a trig function of something that grows keeps going round, no limit at inf*/
static bool keeps_going_round(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *c, *rest = NULL, *k;
    bool ok;

    if(e->type != NODE_OPERATOR || !has_symbol(e, var->op.symbol))
        return false;
    switch(optype(e)) {
    case OP_SIN: case OP_COS: case OP_TAN: case OP_SEC: case OP_CSC: case OP_COT:
        k = slope_of(ast_ChildGet(e, 0), var);
        ok = k != NULL && !has_symbol(k, var->op.symbol) && !is_ast_int(k, 0); /*3x+1 goes round at a steady rate, x^2 and sqrt(x) don't*/
        ast_Cleanup(k);
        return ok;
    case OP_ADD: case OP_MULT:
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
            if(!has_symbol(c, var->op.symbol))
                continue;
            if(rest != NULL)
                return false;
            rest = c;
        }
        return rest != NULL && keeps_going_round(rest, var);
    default:
        return false;
    }
}

/*squeeze page: -|g| <= f <= |g|, then 0 <= lim f <= 0. g is what the sin or cos is times. last gets the final line*/
static void squeeze_lines(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, pcas_ast_t *g, bool is_sin, step_t **last) {
    pcas_ast_t *size, *lower;
    step_t *n;

    if(s == NULL)
        return;
    size = ast_MakeUnary(OP_ABS, ast_Copy(g));
    simplify(size, SIMP_ALL);
    lower = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(size));
    simplify(lower, SIMP_ALL);
    steps_rule(l, is_sin ? "-1 <= sin <= 1" : "-1 <= cos <= 1");
    n = steps_eq(s, ast_Copy(f), size);
    if(n == NULL) {
        ast_Cleanup(lower);
        return;
    }
    n->eq[0].low = lower;
    n->eq[0].low_rel = n->eq[0].rel = 'l';
    steps_rule(n, "lim g = lim h");
    n = steps_eq(s, lim(f, var, a, dir), ast_MakeInt(0));
    if(n != NULL) {
        n->eq[0].low = ast_MakeInt(0);
        n->eq[0].low_rel = n->eq[0].rel = 'l';
    }
    *last = n;
}

/*0 for a sin or cos with no value at a times something going to 0 (x^2 cos(9/x)), it's stuck between -1 and 1. at inf one always is, over somthing going there too (sin(x)/x). new, NULL if not. s and l are the page, *last the line it ended on*/
static pcas_ast_t *squeezed(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, steps_t *s, step_t *l, step_t **last) {
    pcas_ast_t *c, *rest, *t, *top, *out = NULL;
    bool far = inf_sign(a) != 0, over = far && isoptype(f, OP_DIV);

    top = over ? ast_ChildGet(f, 0) : f;
    if(over && (isoptype(top, OP_SIN) || isoptype(top, OP_COS))) {
        rest = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(f, 1)));
        t = limit_of(rest, var, a, NULL, false, dir);
        if(t != NULL && is_ast_int(t, 0)) {
            squeeze_lines(s, l, f, var, a, dir, rest, isoptype(top, OP_SIN), last);
            ast_Cleanup(rest);
            return t;
        }
        ast_Cleanup(rest);
        ast_Cleanup(t);
        return NULL;
    }
    if(!isoptype(top, OP_MULT))
        return NULL;
    for(c = ast_ChildGet(top, 0); c != NULL && out == NULL; c = c->next) {
        if((!isoptype(c, OP_SIN) && !isoptype(c, OP_COS)) || (!far && defined_at(c, var, a)))
            continue;
        rest = others(top, c);
        if(rest != NULL && over)
            rest = ast_MakeBinary(OP_DIV, rest, ast_Copy(ast_ChildGet(f, 1)));
        if(rest == NULL || pcas_cancelled) { /*oom, a copy short a factor would say 0 wrong*/
            ast_Cleanup(rest);
            return NULL;
        }
        t = limit_of(rest, var, a, NULL, false, dir);
        if(t != NULL && is_ast_int(t, 0)) {
            out = t;
            squeeze_lines(s, l, f, var, a, dir, rest, isoptype(c, OP_SIN), last);
        } else {
            ast_Cleanup(t);
        }
        ast_Cleanup(rest);
    }
    return out;
}

/*sum of the limits of a sum's terms, or of (a + b)/c as a/c + b/c, when each is a number. at inf a whole sum doesn't go through limit_far (sin(x)/x + 2). new, NULL if not*/
static pcas_ast_t *sum_of_limits(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, steps_t *s, step_t *l, step_t **last) {
    pcas_ast_t *top = NULL, *bottom = NULL, *c, *t, *lt, *total, *terms = s != NULL ? ast_MakeOperator(OP_ADD) : NULL;
    step_t *n;
    double v;

    if(isoptype(f, OP_ADD))
        top = f;
    else if(isoptype(f, OP_DIV) && isoptype(ast_ChildGet(f, 0), OP_ADD)) {
        top = ast_ChildGet(f, 0);
        bottom = ast_ChildGet(f, 1);
    }
    if(top == NULL || (total = ast_MakeOperator(OP_ADD)) == NULL) {
        ast_Cleanup(terms);
        return NULL;
    }
    for(c = ast_ChildGet(top, 0); c != NULL; c = c->next) {
        t = bottom != NULL ? ast_MakeBinary(OP_DIV, ast_Copy(c), ast_Copy(bottom)) : c;
        lt = t != NULL && !pcas_cancelled ? limit_of(t, var, a, NULL, false, dir) : NULL; /*oom leaves t short a child*/
        if(terms != NULL && t != NULL)
            ast_ChildAppend(terms, lim(t, var, a, dir));
        if(t != c)
            ast_Cleanup(t);
        if(lt == NULL || !approx_double(lt, &v) || pcas_cancelled) { /*one that is inf, dne or won't come out says nothing about the sum*/
            ast_Cleanup(lt);
            ast_Cleanup(total);
            ast_Cleanup(terms);
            return NULL;
        }
        ast_ChildAppend(total, lt);
    }
    if(terms != NULL) { /*lim a + lim b, then each one worked out, 2 + 0*/
        n = step(s, l, "lim (u + v) = lim u + lim v", terms);
        *last = step(s, n, "lim u = U, lim v = V", ast_Copy(total));
    }
    simplify(total, SIMP_ALL);
    return total;
}

/*page for a limit that keeps going round: f at the top of its sin(x) or cos(x), then at the bottom. NULL with no sin(x) or cos(x) of the bare letter*/
static step_t *round_lines(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var) {
    static const char *const spots[2][2] = { { "x = 0, 2pi, ...", "x = pi, 3pi, ..." }, { "x = pi/2, 5pi/2, ...", "x = 3pi/2, 7pi/2, ..." } };
    pcas_ast_t *found[STEPS_FOUND_MAX], *at[2], *v[2];
    bool sine = steps_find(f, OP_SIN, found, 0) > 0;
    double x[2];
    step_t *n = NULL;
    int i;

    if(s == NULL || (!sine && steps_find(f, OP_COS, found, 0) == 0) || !ast_Compare(ast_ChildGet(found[0], 0), var))
        return NULL;
    at[0] = sine ? ast_MakeBinary(OP_DIV, ast_MakeSymbol(SYM_PI), ast_MakeInt(2)) : ast_MakeInt(0);
    at[1] = sine ? ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(3), ast_MakeSymbol(SYM_PI)), ast_MakeInt(2)) : ast_MakeSymbol(SYM_PI);
    for(i = 0; i < 2; i++) {
        v[i] = ast_Copy(f);
        substitute(v[i], var, at[i]);
        simplify(v[i], SIMP_ALL);
        ast_Cleanup(at[i]);
    }
    if(approx_double(v[0], &x[0]) && approx_double(v[1], &x[1]) && x[0] != x[1]) {
        n = step(s, l, spots[sine][0], v[0]);
        return step(s, n, spots[sine][1], v[1]);
    }
    ast_Cleanup(v[0]);
    ast_Cleanup(v[1]);
    return NULL;
}

/*t is c b^x with c and b numbers over 0, b not 1*/
static bool exp_of_x(pcas_ast_t *t, pcas_ast_t *var, double *bv) {
    pcas_ast_t *p = t;
    double cv = 1;

    if(isoptype(t, OP_MULT) && ast_ChildLength(t) == 2 && !has_symbol(ast_ChildGet(t, 0), var->op.symbol) && approx_double(ast_ChildGet(t, 0), &cv) && cv > 0)
        p = ast_ChildGet(t, 1);
    if(!isoptype(p, OP_POW) || !ast_Compare(ast_ChildGet(p, 1), var) || has_symbol(ast_ChildGet(p, 0), var->op.symbol) || !approx_double(ast_ChildGet(p, 0), bv))
        return false;
    return *bv > 0 && *bv != 1;
}

/*ln(2^x + 3^x) as ln(3^x) + ln(1 + 2^x/3^x), true when one was split*/
static bool dominant_logs(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *c, *sum, *big, *small;
    double v1, v2;
    bool did = false;

    if(e->type != NODE_OPERATOR)
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        did = dominant_logs(c, var) || did;
    if(!isoptype(e, OP_LOG) || !isoptype(ast_ChildGet(e, 1), OP_ADD) || ast_ChildLength(ast_ChildGet(e, 1)) != 2)
        return did;
    sum = ast_ChildGet(e, 1);
    if(!exp_of_x(ast_ChildGet(sum, 0), var, &v1) || !exp_of_x(ast_ChildGet(sum, 1), var, &v2) || v1 == v2)
        return did;
    big = v1 > v2 ? ast_ChildGet(sum, 0) : ast_ChildGet(sum, 1);
    small = v1 > v2 ? ast_ChildGet(sum, 1) : ast_ChildGet(sum, 0);
    replace_node(e, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_LOG, ast_Copy(ast_ChildGet(e, 0)), ast_Copy(big)),
            ast_MakeBinary(OP_LOG, ast_Copy(ast_ChildGet(e, 0)), ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_DIV, ast_Copy(small), ast_Copy(big))))));
    return true;
}

/*the first floor, ceil or sign with var in it*/
static pcas_ast_t *find_step(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *c, *r;

    if(e->type != NODE_OPERATOR || !has_symbol(e, var->op.symbol))
        return NULL;
    if(isoptype(e, OP_INT) || isoptype(e, OP_CEIL) || isoptype(e, OP_SIGN))
        return e;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if((r = find_step(c, var)) != NULL)
            return r;
    return NULL;
}

/*limit with floor, ceil and sign swapped for the constant they are on that side of a jump, dir 0 does both (dne if they differ). NULL when nothing jumps at a*/
static pcas_ast_t *step_limit(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir) {
    pcas_ast_t *g, *t, *out = NULL, *other;
    double av, v, up, down, k;
    int heading, side;

    if(!has_operator(f, OP_INT) && !has_operator(f, OP_CEIL) && !has_operator(f, OP_SIGN))
        return NULL;
    if(!approx_double(a, &av) || (g = ast_Copy(f)) == NULL)
        return NULL;
    if((t = find_step(g, var)) == NULL) {
        ast_Cleanup(g);
        return NULL;
    }
    if(!number_at(ast_ChildGet(t, 0), var, av, &v) || !number_at(ast_ChildGet(t, 0), var, av + 1e-6, &up) || !number_at(ast_ChildGet(t, 0), var, av - 1e-6, &down)
       || fabs(v - floor(v + 0.5)) > 1e-9 || (isoptype(t, OP_SIGN) && fabs(v) > 1e-9) || up == down) {
        ast_Cleanup(g);
        return NULL; /*not at a jump, or no telling which way g goes*/
    }
    heading = up > down ? 1 : -1;
    if(dir == 0) { /*left and right, equal is the limit*/
        out = step_limit(f, var, a, 1);
        other = step_limit(f, var, a, -1);
        if(out != NULL && other != NULL && !ast_Compare(out, other)) {
            ast_Cleanup(out);
            out = ast_MakeSymbol(SYM_DNE);
        }
        ast_Cleanup(other);
        ast_Cleanup(g);
        return out;
    }
    side = dir > 0 ? 1 : -1;
    v = floor(v + 0.5);
    k = isoptype(t, OP_SIGN) ? (double)(side * heading) : isoptype(t, OP_CEIL) ? (side * heading > 0 ? v + 1 : v) : (side * heading > 0 ? v : v - 1);
    replace_node(t, ast_MakeInt((long)k));
    simplify(g, SIMP_ALL);
    out = limit_of(g, var, a, NULL, false, dir);
    ast_Cleanup(g);
    return out;
}

/*b^e with x in both (sin(x)/x)^(1/x^2): e^(lim of e ln(b)), NULL when that has no finite limit*/
static pcas_ast_t *power_limit(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir) {
    pcas_ast_t *g, *L, *out = NULL, *base, *ex;
    bool root = isoptype(f, OP_ROOT); /*x^2 root of b is b^(1/x^2)*/

    if(!root && !isoptype(f, OP_POW))
        return NULL;
    base = ast_ChildGet(f, root ? 1 : 0);
    ex = ast_ChildGet(f, root ? 0 : 1);
    if(!has_symbol(base, var->op.symbol) || !has_symbol(ex, var->op.symbol))
        return NULL;
    g = ast_MakeBinary(OP_MULT, root ? ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ex)) : ast_Copy(ex), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(base)));
    if(g == NULL)
        return NULL;
    simplify(g, SIMP_ALL);
    L = limit_of(g, var, a, NULL, false, dir);
    ast_Cleanup(g);
    if(L != NULL && !has_symbol(L, SYM_INF) && !has_symbol(L, SYM_DNE) && !has_symbol(L, var->op.symbol)) {
        out = ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), L);
        simplify(out, SIMP_ALL);
    } else {
        ast_Cleanup(L);
    }
    return out;
}

/*new, NULL when there isn't one or it gives up. s NULL for no steps, root when the limit is the whole input, dir 1 / -1 from one side*/
static pcas_ast_t *limit_of(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, steps_t *s, bool root, int dir) {
    pcas_ast_t *g, *top, *bottom, *t, *b, *out = NULL;
    step_t *l = NULL, *end;
    bool cancelled, tan;
    int tries;

    if(s != NULL && (t = lim(f, var, a, dir)) != NULL) {
        simplify(ast_ChildGet(t, 0), SIMP_LIGHT); /*x^2_1 parses as x^2+-1*1, it showed a lone minus*/
        l = steps_expr(s, t);
    }
    end = l;
    if(inf_sign(a) != 0) {
        out = limit_far(f, var, inf_sign(a), root);
        if(out != NULL) {
            step_t *before = l;
            const char *last = "1/x -> 0";

            l = over_power(s, l, f, var, a);
            if(l == before)
                l = conjugate_steps(s, l, f, var, a);
            if(l == before) {
                l = inf_lhopital(s, l, f, var, a);
                if(l != before)
                    last = "x = inf";
            }
            step(s, l, l != before ? last : "x = inf", ast_Copy(out));
        } else if(!pcas_cancelled && (out = squeezed(f, var, a, dir, s, l, &end)) != NULL) {
            step(s, end, "g <= f <= h, lim g = lim h = L", ast_Copy(out));
        } else if(!pcas_cancelled && (out = sum_of_limits(f, var, a, dir, s, l, &end)) != NULL) {
            step(s, end, NULL, ast_Copy(out));
        } else if(root && !pcas_cancelled && keeps_going_round(f, var)) {
            out = ast_MakeSymbol(SYM_DNE);
            end = round_lines(s, l, f, var);
            step(s, end != NULL ? end : l, end != NULL ? "L1 != L2" : "-1 <= sin x <= 1", ast_Copy(out));
        } else if(!pcas_cancelled && (has_operator(f, OP_SINH) || has_operator(f, OP_COSH) || has_operator(f, OP_TANH)) && (g = ast_Copy(f)) != NULL) {
            hyper_to_exp(g); /*sinh(x)/e^x*/
            simplify(g, SIMP_LIGHT);
            steps_rule(l, "sinh x = (e^x - e^(-x))/2");
            out = limit_of(g, var, a, s, root, dir);
            ast_Cleanup(g);
        } else if(!pcas_cancelled && inf_sign(a) > 0 && (g = ast_Copy(f)) != NULL) {
            if(dominant_logs(g, var)) { /*ln(2^x + 3^x) is x ln(3) + ln(1 + (2/3)^x)*/
                simplify(g, SIMP_ALL);
                out = limit_of(g, var, a, s, root, dir);
            }
            ast_Cleanup(g);
            if(out == NULL && !pcas_cancelled) /*(2^x + 3^x)^(1/x) is e to that over x*/
                out = power_limit(f, var, a, dir);
        }
        return out;
    }
    if(has_symbol(a, SYM_INF)) /*inf+1, 2inf*/
        return NULL;
    if(!pcas_cancelled && (out = step_limit(f, var, a, dir)) != NULL) {
        step(s, l, "floor, ceil and sign are constant on each side", ast_Copy(out));
        return out;
    }
    if((out = squeezed(f, var, a, dir, s, l, &end)) != NULL) {
        step(s, end, "g <= f <= h, lim g = lim h = L", ast_Copy(out));
        return out;
    }
    tan = has_operator(f, OP_TAN) && !defined_at(f, var, a);
    if((g = ast_Copy(f)) != NULL && to_sincos(g, tan) && !pcas_cancelled) { /*cancelled leaves it unchagned, it'd go round forever*/
        if(tan)
            steps_rule(l, "tan x = sin(x)/cos(x)");
        if(has_operator(f, OP_SEC))
            steps_rule(l, "sec x = 1/cos(x)");
        if(has_operator(f, OP_CSC))
            steps_rule(l, "csc x = 1/sin(x)");
        if(has_operator(f, OP_COT))
            steps_rule(l, "cot x = cos(x)/sin(x)"); /*the recursion starts its own line*/
        out = limit_of(g, var, a, s, root, dir);
        ast_Cleanup(g);
        return out;
    }
    ast_Cleanup(g);
    if(dir != 0 && (g = ast_Copy(f)) != NULL) { /*abs(x-3) from the right is x-3*/
        if(drop_abs(g, var, a, dir) > 0) {
            steps_rule(l, dir > 0 ? "|x| = x for x > 0" : "|x| = -x for x < 0");
            out = limit_of(g, var, a, s, root, dir);
            ast_Cleanup(g);
            return out;
        }
        ast_Cleanup(g);
    }
    g = ast_Copy(f);
    if(dir != 0 && !real_beside(f, var, a, dir)) {  /*sqrt(x) at 0 from the left*/
        ast_Cleanup(g);
        return NULL;
    }
    if(defined_at(f, var, a)) {
        ast_Cleanup(g);
        return plug_in(s, l, f, var, a, value_at(f, var, a));
    }
    if(g == NULL || pcas_cancelled) {
        ast_Cleanup(g);
        return NULL;
    }
    comdenom(g, true); /*one fraction, top and bottom factored*/
    if(!isoptype(g, OP_DIV)) { /*not a fraction and not defined there, e^(1/x) at 0*/
        ast_Cleanup(g);
        out = pcas_cancelled ? NULL : power_limit(f, var, a, dir);
        return out != NULL ? out : sides(f, var, a, dir, root, s, l);
    }
    if(!ast_Compare(g, f))
        l = step(s, l, "a/b + c/d = (ad + bc)/(bd)",lim(g, var, a, dir));
    top = ast_Copy(ast_ChildGet(g, 0));
    bottom = ast_Copy(ast_ChildGet(g, 1));
    ast_Cleanup(g);

    for(tries = 0; tries < TRIES_MAX && !pcas_cancelled; tries++) {
        if(!defined_at(bottom, var, a)) /*x e^(1/x) over 1, no limit to find this way*/
            break;
        if(defined_at(top, var, a)) {
            t = value_at(top, var, a);
        } else { /*ln(sin(x)/x) over x^2, a 0 from its own limit is what l'hopital needs*/
            t = tries < 3 ? limit_of(top, var, a, NULL, false, dir) : NULL;
            if(t != NULL && !is_ast_int(t, 0)) {
                ast_Cleanup(t);
                t = NULL;
            }
        }
        b = value_at(bottom, var, a);
        if(t == NULL || b == NULL) {
            ast_Cleanup(t);
            ast_Cleanup(b);
            break;
        }

        if(!is_ast_int(b, 0)) {
            out = ast_MakeBinary(OP_DIV, t, b);
            simplify(out, SIMP_ALL);
            g = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom));
            plug_in(s, l, g, var, a, out);
            ast_Cleanup(g);
            break;
        }
        if(!is_ast_int(t, 0)) { /*something over 0, no limit*/
            ast_Cleanup(t);
            ast_Cleanup(b);
            break;
        }
        ast_Cleanup(t);
        ast_Cleanup(b);

        /*0/0: what top and bottom share comes off first, then l'hopital*/
        g = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom));
        if(g == NULL)
            break;
        if(s != NULL && l != NULL) { /*the values in as written, then the 0/0 they make, then the factored form if it differs*/
            pcas_ast_t *zero = ast_MakeBinary(OP_DIV, ast_MakeInt(0), ast_MakeInt(0)), *ft = ast_Copy(top), *fb = ast_Copy(bottom), *fg;

            ast_Cleanup(plug_in(s, l, g, var, a, zero));
            l = &s->line[s->n - 1];
            factor(ft, FAC_POLYNOMIAL);
            factor(fb, FAC_POLYNOMIAL);
            if(!steps_same(ft, top) || !steps_same(fb, bottom)) {
                fg = ast_MakeBinary(OP_DIV, ft, fb);
                steps_rule(l, "p(x) = (x - r) q(x)");
                l = step(s, l, NULL, lim(fg, var, a, dir));
                ast_Cleanup(fg);
            } else {
                ast_Cleanup(ft);
                ast_Cleanup(fb);
            }
            if(l == NULL) {
                ast_Cleanup(g);
                break;
            }
        }
        cancelled = cancel_fractions(g);
        if(!isoptype(g, OP_DIV)) { /*cancelled all the way down*/
            l = step(s, l, "(u v)/(u w) = v/w", lim(g, var, a, dir));
            out = defined_at(g, var, a) ? plug_in(s, l, g, var, a, value_at(g, var, a)) : NULL;
            ast_Cleanup(g);
            break;
        }
        if(cancelled) {
            ast_Cleanup(top);
            ast_Cleanup(bottom);
            top = ast_Copy(ast_ChildGet(g, 0));
            bottom = ast_Copy(ast_ChildGet(g, 1));
            l = step(s, l, "(u v)/(u w) = v/w", lim(g, var, a, dir));
        } else {
            t = slope_of(top, var);
            b = slope_of(bottom, var);
            ast_Cleanup(top);
            ast_Cleanup(bottom);
            top = t;
            bottom = b;
            ast_Cleanup(g);
            g = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom));
            l = step(s, l, "lim f/g = lim f'/g'",lim(g, var, a, dir));
            if(g != NULL && (!defined_at(top, var, a) || !defined_at(bottom, var, a))) { /*(cos(x)/sin(x) - 1/x)/(2x) over one bar, like at the start*/
                comdenom(g, true);
                if(isoptype(g, OP_DIV)) {
                    ast_Cleanup(top);
                    ast_Cleanup(bottom);
                    top = ast_Copy(ast_ChildGet(g, 0));
                    bottom = ast_Copy(ast_ChildGet(g, 1));
                }
            }
        }
        ast_Cleanup(g);
    }
    ast_Cleanup(top);
    ast_Cleanup(bottom);
    if(out == NULL && !pcas_cancelled)
        out = power_limit(f, var, a, dir);
    return out != NULL ? out : sides(f, var, a, dir, root, s, l);
}

int limit_side(pcas_ast_t *e) {
    pcas_ast_t *d = ast_ChildGet(e, 3);

    if(d == NULL)
        return 0;
    if(isoptype(d, OP_MULT) && ast_ChildLength(d) == 2 && is_ast_int(ast_ChildGet(d, 0), -1) && is_ast_int(ast_ChildGet(d, 1), 1)) /*-1 as typed, the steps get it unsimplifyed*/
        return -1;
    return is_ast_int(d, 1) ? 1 : is_ast_int(d, -1) ? -1 : 2;
}

/*an i out of f and a with none in them is a root of a negative. simplify pulls those out front as i sqrt(..) before far or real() see them*/
static pcas_ast_t *real_limit(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, steps_t *s, bool root, int dir) {
    pcas_ast_t *out = limit_of(f, var, a, s, root, dir);

    if(out != NULL && has_imaginary_node(out) && !has_imaginary_node(f) && !has_imaginary_node(a)) {
        ast_Cleanup(out);
        return NULL;
    }
    return out;
}

/*root: e is the whole thing simplify got. an inf anywhere else turns into inf - inf = 0*/
static bool limits(pcas_ast_t *e, bool root) {
    pcas_ast_t *child, *out;
    bool changed = false;

    if(pcas_cancelled || e->type != NODE_OPERATOR)
        return false;
    for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
        changed |= limits(child, false);
    if(!isoptype(e, OP_LIMIT) || ast_ChildGet(e, 1)->type != NODE_SYMBOL || limit_side(e) == 2)
        return changed;

    out = real_limit(ast_ChildGet(e, 0), ast_ChildGet(e, 1), ast_ChildGet(e, 2), NULL, root, limit_side(e));
    if(out == NULL)
        return changed;
    replace_node(e, out);
    return true;
}

bool eval_limit_nodes(pcas_ast_t *e) {
    return limits(e, true);
}

bool steps_limit(pcas_ast_t *l, steps_t *out) {
    pcas_ast_t *v;

    out->n = 0;
    if(!isoptype(l, OP_LIMIT) || ast_ChildGet(l, 1)->type != NODE_SYMBOL || limit_side(l) == 2)
        return false;
    v = real_limit(ast_ChildGet(l, 0), ast_ChildGet(l, 1), ast_ChildGet(l, 2), out, true, limit_side(l));
    if(v == NULL || pcas_cancelled) {
        ast_Cleanup(v);
        steps_free(out);
        return false;
    }
    ast_Cleanup(v);
    steps_shown(out);
    return true;
}
