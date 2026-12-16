/*Fluxion: given(), answers from facts about a function nobody wrote down. not in upstream PineappleCAS.*/

#include "given.h"

#ifndef FLX_NO_GIVEN

#include <stdlib.h>

#define G_BASES 3
#define G_POINTS 8
#define G_DIM (G_BASES * G_POINTS)
#define FMAX 30000L /*numerator and denominator limit, so a product of two fits in a long*/

typedef struct {
    long n, d;
} frac;

/*what each (function, end) pair of the unknown antiderivative gets in a row, and the part of the expression that has no integral in it*/
typedef struct {
    frac v[G_DIM];
    pcas_ast_t *k;
} lin_t;

typedef struct {
    pcas_ast_t *base[G_BASES], *point[G_POINTS];
    int nbases, npoints;
    const char *why;
} ctx_t;

static long gcd_l(long a, long b) {
    long t;

    while(b != 0) {
        t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static frac fr(long n, long d) {
    frac r;
    long g = gcd_l(n < 0 ? -n : n, d);

    if(g > 1) {
        n /= g;
        d /= g;
    }
    r.n = n;
    r.d = d;
    return r;
}

static bool fits(frac f) {
    return f.n <= FMAX && f.n >= -FMAX && f.d <= FMAX;
}

static frac fadd(frac a, frac b) {
    return fr(a.n * b.d + b.n * a.d, a.d * b.d);
}

static frac fmul(frac a, frac b) {
    return fr(a.n * b.n, a.d * b.d);
}

static frac fdiv(frac a, frac b) {
    return b.n < 0 ? fr(-a.n * b.d, a.d * -b.n) : fr(a.n * b.d, a.d * b.n);
}

static frac fneg(frac a) {
    frac r;

    r.n = -a.n;
    r.d = a.d;
    return r;
}

static bool is_zero(frac f) {
    return f.n == 0;
}

static bool is_one(frac f) {
    return f.n == 1 && f.d == 1;
}

/*a number node as a small fraction*/
static bool frac_of(pcas_ast_t *e, frac *f) {
    mp_small n, d;

    if(e->type != NODE_NUMBER || mp_rat_to_ints(e->op.num, &n, &d) != MP_OK || d <= 0 || n > FMAX || n < -FMAX || d > FMAX)
        return false;
    *f = fr(n, d);
    return true;
}

static pcas_ast_t *frac_tree(frac f) {
    if(f.d == 1)
        return ast_MakeInt(f.n);
    return ast_MakeBinary(OP_DIV, ast_MakeInt(f.n), ast_MakeInt(f.d));
}

/*c times e, takes e. 1 and -1 stay out of the way*/
static pcas_ast_t *term_tree(frac c, pcas_ast_t *e) {
    if(is_one(c))
        return e;
    if(c.n == -1 && c.d == 1)
        return ast_MakeBinary(OP_MULT, ast_MakeInt(-1), e);
    return ast_MakeBinary(OP_MULT, frac_tree(c), e);
}

/*a + b, takes both, a NULL one is nothing. a sum stays one sum*/
static pcas_ast_t *plus(pcas_ast_t *a, pcas_ast_t *b) {
    if(a == NULL)
        return b;
    if(b == NULL)
        return a;
    if(isoptype(a, OP_ADD)) {
        ast_ChildAppend(a, b);
        return a;
    }
    return ast_MakeBinary(OP_ADD, a, b);
}

static bool has_integral(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return false;
    if(optype(e) == OP_INTEGRAL)
        return true;
    for(c = e->op.operator.base; c != NULL; c = c->next)
        if(has_integral(c))
            return true;
    return false;
}

/*g with the integration letter written as x, so sin(t)^4 dt and sin(x)^4 dx are one function. index in base, or -1*/
static int base_of(ctx_t *c, pcas_ast_t *g, pcas_ast_t *var) {
    pcas_ast_t *copy = ast_Copy(g), *x = ast_MakeSymbol(SYM_X);
    int i;

    if(copy == NULL || x == NULL) {
        ast_Cleanup(copy);
        ast_Cleanup(x);
        c->why = "no memory";
        return -1;
    }
    if(copy->type == NODE_SYMBOL && copy->op.symbol == var->op.symbol) {
        ast_Cleanup(copy);
        copy = x;
    } else {
        if(var->op.symbol != SYM_X)
            substitute(copy, var, x);
        ast_Cleanup(x);
    }
    for(i = 0; i < c->nbases; i++)
        if(steps_same(copy, c->base[i])) {
            ast_Cleanup(copy);
            return i;
        }
    if(c->nbases == G_BASES) {
        ast_Cleanup(copy);
        c->why = "given: 3 functions";
        return -1;
    }
    c->base[c->nbases] = copy;
    return c->nbases++;
}

static int point_of(ctx_t *c, pcas_ast_t *a) {
    pcas_ast_t *copy;
    int i;

    for(i = 0; i < c->npoints; i++)
        if(steps_same(a, c->point[i]))
            return i;
    if(c->npoints == G_POINTS) {
        c->why = "given: 8 ends";
        return -1;
    }
    copy = ast_Copy(a);
    if(copy == NULL) {
        c->why = "no memory";
        return -1;
    }
    c->point[c->npoints] = copy;
    return c->npoints++;
}

/*coef times e added to the part without integrals*/
static void add_const(lin_t *L, frac coef, pcas_ast_t *e) {
    L->k = plus(L->k, term_tree(coef, ast_Copy(e)));
}

/*coef times the integral of h in x from a to b*/
static void lin_integrand(ctx_t *c, lin_t *L, pcas_ast_t *h, pcas_ast_t *x, pcas_ast_t *a, pcas_ast_t *b, frac coef) {
    pcas_ast_t *g = h, *own = NULL, *k, *span;
    frac f, num;
    int bi, pa, pb, count = 0;

    if(c->why != NULL)
        return;
    if(!fits(coef)) {
        c->why = "given: numbers too big";
        return;
    }
    if(isoptype(h, OP_ADD)) {
        for(k = h->op.operator.base; k != NULL; k = k->next)
            lin_integrand(c, L, k, x, a, b, coef);
        return;
    }
    if(isoptype(h, OP_DIV) && frac_of(ast_ChildGet(h, 1), &num) && !is_zero(num)) {
        lin_integrand(c, L, ast_ChildGet(h, 0), x, a, b, fdiv(coef, num));
        return;
    }
    if(isoptype(h, OP_MULT)) {
        for(k = h->op.operator.base; k != NULL && fits(coef); k = k->next)
            if(frac_of(k, &f))
                coef = fmul(coef, f);
            else
                count++;
        if(!fits(coef)) {
            c->why = "given: numbers too big";
            return;
        }
        if(count == 1) {
            for(k = h->op.operator.base; k != NULL && frac_of(k, &f); k = k->next)
                ;
            g = k;
        } else if(count > 1) {
            own = ast_MakeOperator(OP_MULT);
            for(k = h->op.operator.base; k != NULL; k = k->next)
                if(!frac_of(k, &f)) {
                    span = ast_Copy(k);
                    if(ast_ChildAppend(own, span) != E_SUCCESS) { /*oom, own is NULL or span is*/
                        ast_Cleanup(span);
                        break;
                    }
                }
            if(own == NULL) {
                c->why = "no memory";
                return;
            }
            g = own;
        } else {
            g = NULL; /*just numbers, a constant*/
        }
    } else if(h->type == NODE_NUMBER && frac_of(h, &f)) {
        coef = fmul(coef, f);
        g = NULL;
        if(!fits(coef)) {
            c->why = "given: numbers too big";
            return;
        }
    }
    if(g == NULL) { /*c times (b - a)*/
        span = ast_MakeBinary(OP_ADD, ast_Copy(b), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a)));
        L->k = plus(L->k, term_tree(coef, span));
        return;
    }
    bi = base_of(c, g, x);
    pa = bi >= 0 ? point_of(c, a) : -1;
    pb = pa >= 0 ? point_of(c, b) : -1;
    ast_Cleanup(own);
    if(pb < 0)
        return;
    L->v[bi * G_POINTS + pb] = fadd(L->v[bi * G_POINTS + pb], coef);
    L->v[bi * G_POINTS + pa] = fadd(L->v[bi * G_POINTS + pa], fneg(coef));
    if(!fits(L->v[bi * G_POINTS + pb]) || !fits(L->v[bi * G_POINTS + pa]))
        c->why = "given: numbers too big";
}

/*e as numbers times integrals plus the rest, coef times it, into L*/
static void lin_expr(ctx_t *c, lin_t *L, pcas_ast_t *e, frac coef) {
    pcas_ast_t *k, *inner = NULL;
    frac f, num;
    int others = 0;

    if(c->why != NULL)
        return;
    if(!fits(coef)) {
        c->why = "given: numbers too big";
        return;
    }
    if(!has_integral(e)) {
        add_const(L, coef, e);
        return;
    }
    if(optype(e) == OP_INTEGRAL) {
        if(ast_ChildLength(e) < 4) {
            c->why = "integral: definite";
            return;
        }
        if(ast_ChildGet(e, 1)->type != NODE_SYMBOL) {
            c->why = "given: linear in integrals";
            return;
        }
        lin_integrand(c, L, ast_ChildGet(e, 0), ast_ChildGet(e, 1), ast_ChildGet(e, 2), ast_ChildGet(e, 3), coef);
        return;
    }
    if(optype(e) == OP_ADD) {
        for(k = e->op.operator.base; k != NULL; k = k->next)
            lin_expr(c, L, k, coef);
        return;
    }
    if(optype(e) == OP_DIV && frac_of(ast_ChildGet(e, 1), &num) && !is_zero(num)) {
        lin_expr(c, L, ast_ChildGet(e, 0), fdiv(coef, num));
        return;
    }
    if(optype(e) == OP_MULT) {
        for(k = e->op.operator.base; k != NULL && fits(coef); k = k->next) {
            if(frac_of(k, &f))
                coef = fmul(coef, f);
            else if(has_integral(k) && inner == NULL)
                inner = k;
            else
                others++;
        }
        if(inner != NULL && others == 0 && fits(coef)) {
            lin_expr(c, L, inner, coef);
            return;
        }
    }
    c->why = "given: linear in integrals";
}

static void lin_free(lin_t *L) {
    ast_Cleanup(L->k);
    L->k = NULL;
}

static void lin_init(lin_t *L) {
    int i;

    for(i = 0; i < G_DIM; i++)
        L->v[i] = fr(0, 1);
    L->k = NULL;
}

/*the lam that make sum lam_i R_i = T, free ones 0. false when there isn't a way (not enough facts)*/
static bool combine(frac *lam, const lin_t *R, int nf, const lin_t *T, int dim) {
    frac m[G_DIM][GIVEN_FACTS + 1], t, p;
    int pivot_row[GIVEN_FACTS], rows = 0, i, j, r, col;

    for(i = 0; i < dim; i++) {
        for(j = 0; j < nf; j++)
            m[i][j] = R[j].v[i];
        m[i][nf] = T->v[i];
    }
    for(col = 0; col < nf; col++) {
        pivot_row[col] = -1;
        for(r = rows; r < dim && is_zero(m[r][col]); r++)
            ;
        if(r == dim)
            continue;
        for(j = 0; j <= nf; j++) {
            t = m[r][j];
            m[r][j] = m[rows][j];
            m[rows][j] = t;
        }
        p = m[rows][col];
        for(j = 0; j <= nf; j++) {
            m[rows][j] = fdiv(m[rows][j], p);
            if(!fits(m[rows][j]))
                return false;
        }
        for(r = 0; r < dim; r++) {
            if(r == rows || is_zero(m[r][col]))
                continue;
            p = m[r][col];
            for(j = 0; j <= nf; j++) {
                t = fmul(p, m[rows][j]);
                if(!fits(t))
                    return false;
                m[r][j] = fadd(m[r][j], fneg(t));
                if(!fits(m[r][j]))
                    return false;
            }
        }
        pivot_row[col] = rows++;
    }
    for(r = rows; r < dim; r++)
        if(!is_zero(m[r][nf]))
            return false;
    for(col = 0; col < nf; col++)
        lam[col] = pivot_row[col] >= 0 ? m[pivot_row[col]][nf] : fr(0, 1);
    return true;
}

static const char *rule_for(const frac *lam, int nf) {
    int used = 0, i, first = -1, second = -1;

    for(i = 0; i < nf; i++)
        if(!is_zero(lam[i])) {
            if(used == 0)
                first = i;
            else if(used == 1)
                second = i;
            used++;
        }
    if(used == 1 && is_one(lam[first]))
        return "dummy variable";
    if(used == 1 && lam[first].n == -1 && lam[first].d == 1)
        return "reverse limits";
    if(used == 2 && lam[first].d == 1 && lam[second].d == 1 && (lam[first].n == 1 || lam[first].n == -1) && (lam[second].n == 1 || lam[second].n == -1) && lam[first].n + lam[second].n != -2)
        return "adjacent intervals"; /*a sum or a difference of two, not the reverse of a sum*/
    return "known integrals";
}

static pcas_ast_t *given_integrals(pcas_ast_t **lhs, pcas_ast_t **rhs, int n, pcas_ast_t *target, steps_t *st, const char **why) {
    ctx_t c;
    lin_t R[GIVEN_FACTS], T;
    frac lam[GIVEN_FACTS];
    pcas_ast_t *k2 = NULL, *left = NULL, *right = NULL, *answer = NULL;
    step_t *l;
    int i;

    c.nbases = c.npoints = 0;
    c.why = NULL;
    for(i = 0; i < G_BASES; i++)
        c.base[i] = NULL;
    for(i = 0; i < G_POINTS; i++)
        c.point[i] = NULL;
    lin_init(&T);
    for(i = 0; i < n && i < GIVEN_FACTS; i++)
        lin_init(&R[i]);
    if(n > GIVEN_FACTS)
        c.why = "given: 8 facts";
    for(i = 0; i < n && c.why == NULL; i++) {
        if(has_integral(rhs[i]) || !has_integral(lhs[i]))
            c.why = "facts: integral = value";
        else
            lin_expr(&c, &R[i], lhs[i], fr(1, 1));
    }
    if(c.why == NULL)
        lin_expr(&c, &T, target, fr(1, 1));
    if(c.why == NULL && !combine(lam, R, n, &T, c.nbases * G_POINTS))
        c.why = "undetermined";
    if(c.why == NULL) {
        k2 = T.k != NULL ? ast_Copy(T.k) : NULL; /*the part with no integral, less what the facts' left sides carry*/
        for(i = 0; i < n; i++)
            if(!is_zero(lam[i]) && R[i].k != NULL)
                k2 = plus(k2, term_tree(fneg(lam[i]), ast_Copy(R[i].k)));
        left = k2;
        right = k2 != NULL ? ast_Copy(k2) : NULL;
        for(i = 0; i < n; i++) {
            if(is_zero(lam[i]))
                continue;
            left = plus(left, term_tree(lam[i], ast_Copy(lhs[i])));
            right = plus(right, term_tree(lam[i], ast_Copy(rhs[i])));
        }
        if(right == NULL) {
            answer = ast_MakeInt(0);
        } else {
            answer = ast_Copy(right);
            if(answer != NULL)
                simplify(answer, SIMP_ALL);
        }
        if(answer == NULL || pcas_cancelled) {
            ast_Cleanup(answer);
            answer = NULL;
            c.why = pcas_oom ? "no memory" : "break";
        } else if(st != NULL) {
            if((l = steps_expr(st, ast_Copy(target))) != NULL) {
                l->as_is = true;
                steps_rule(l, rule_for(lam, n));
            }
            if(left != NULL && (l = steps_expr(st, ast_Copy(left))) != NULL)
                l->as_is = true;
            if(right != NULL && (l = steps_expr(st, ast_Copy(right))) != NULL)
                l->as_is = true;
            if(right == NULL || !steps_same(answer, right))
                steps_expr(st, ast_Copy(answer));
        }
    }
    ast_Cleanup(left);
    ast_Cleanup(right);
    for(i = 0; i < n && i < GIVEN_FACTS; i++)
        lin_free(&R[i]);
    lin_free(&T);
    for(i = 0; i < c.nbases; i++)
        ast_Cleanup(c.base[i]);
    for(i = 0; i < c.npoints; i++)
        ast_Cleanup(c.point[i]);
    if(why != NULL)
        *why = answer == NULL && pcas_oom ? "no memory" : c.why;
    return answer;
}

/*limit laws: facts limit(f,x,a) = value about letters, a target made of them with sum, constant multiple, product, quotient, power and root*/

typedef struct {
    Symbol sym[GIVEN_FACTS];
    pcas_ast_t *at[GIVEN_FACTS], *value[GIVEN_FACTS];
    int side[GIVEN_FACTS], n;
    const char *why;
    unsigned laws;
} lim_t;

enum { LAW_SUM = 1, LAW_MULTIPLE = 2, LAW_PRODUCT = 4, LAW_QUOTIENT = 8, LAW_POWER = 16, LAW_ROOT = 32 };

/*the fact for letter s at a from side*/
static int fact_of(const lim_t *c, char s, pcas_ast_t *at, int side) {
    int i;

    for(i = 0; i < c->n; i++)
        if(c->sym[i] == s && c->side[i] == side && steps_same(at, c->at[i]))
            return i;
    return -1;
}

static bool has_fact_letter(const lim_t *c, pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *k;
    int i;

    if(e->type == NODE_SYMBOL) {
        if(e->op.symbol == var->op.symbol)
            return true;
        for(i = 0; i < c->n; i++)
            if(c->sym[i] == e->op.symbol)
                return true;
        return false;
    }
    if(e->type != NODE_OPERATOR)
        return false;
    for(k = e->op.operator.base; k != NULL; k = k->next)
        if(has_fact_letter(c, k, var))
            return true;
    return false;
}

/*which laws e needs, c->why set when it needs something else. only the parts that change with x or a known letter count*/
static void laws_in(lim_t *c, pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *k;
    int varying = 0;

    if(c->why != NULL || !has_fact_letter(c, e, var) || e->type != NODE_OPERATOR)
        return;
    for(k = e->op.operator.base; k != NULL; k = k->next) {
        if(has_fact_letter(c, k, var))
            varying++;
    }
    switch(optype(e)) {
    case OP_ADD:
        c->laws |= LAW_SUM;
        break;
    case OP_MULT:
        c->laws |= varying > 1 ? LAW_PRODUCT : LAW_MULTIPLE;
        break;
    case OP_DIV:
        c->laws |= has_fact_letter(c, ast_ChildGet(e, 1), var) ? LAW_QUOTIENT : LAW_MULTIPLE;
        break;
    case OP_POW:
        if(has_fact_letter(c, ast_ChildGet(e, 1), var))
            c->why = "given: limit laws only";
        c->laws |= LAW_POWER;
        break;
    case OP_ROOT:
        if(has_fact_letter(c, ast_ChildGet(e, 0), var))
            c->why = "given: limit laws only";
        c->laws |= LAW_ROOT;
        break;
    default:
        c->why = "given: limit laws only";
        break;
    }
    for(k = e->op.operator.base; k != NULL && c->why == NULL; k = k->next)
        laws_in(c, k, var);
}

/*e with x written as the point and each letter that has a fact as limit(letter, x, at [,side])*/
static pcas_ast_t *as_limits(lim_t *c, pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *at, int side) {
    pcas_ast_t *out, *k, *copy;
    pcas_ast_t *child;
    int i;

    if(c->why != NULL)
        return NULL;
    if(e->type == NODE_SYMBOL) {
        if(e->op.symbol == var->op.symbol)
            return ast_Copy(at);
        for(i = 0; i < c->n; i++)
            if(c->sym[i] == e->op.symbol)
                break;
        if(i == c->n)
            return ast_Copy(e);
        if(fact_of(c, e->op.symbol, at, side) < 0) {
            c->why = "given: limit at another point";
            return NULL;
        }
        out = ast_MakeOperator(OP_LIMIT);
        if(out == NULL)
            return NULL;
        copy = ast_MakeSymbol(e->op.symbol);
        ast_ChildAppend(out, copy);
        ast_ChildAppend(out, ast_Copy(var));
        ast_ChildAppend(out, ast_Copy(at));
        if(side != 0)
            ast_ChildAppend(out, ast_MakeInt(side));
        if(ast_ChildGet(out, side != 0 ? 3 : 2) == NULL) { /*an append skipped on oom*/
            ast_Cleanup(out);
            return NULL;
        }
        return out;
    }
    if(e->type != NODE_OPERATOR)
        return ast_Copy(e);
    out = ast_MakeOperator(optype(e));
    if(out == NULL)
        return NULL;
    for(child = e->op.operator.base; child != NULL; child = child->next) {
        k = as_limits(c, child, var, at, side);
        if(k == NULL) {
            ast_Cleanup(out);
            return NULL;
        }
        ast_ChildAppend(out, k);
    }
    return out;
}

/*the target with every limit( of an expression written out by the laws*/
static pcas_ast_t *expand_target(lim_t *c, pcas_ast_t *e) {
    pcas_ast_t *out, *k;
    pcas_ast_t *child;
    int side;

    if(c->why != NULL)
        return NULL;
    if(isoptype(e, OP_LIMIT)) {
        pcas_ast_t *x = ast_ChildGet(e, 1);

        if(x == NULL || x->type != NODE_SYMBOL || ast_ChildGet(e, 2) == NULL) {
            c->why = "given: limit(f, x, a)";
            return NULL;
        }
        side = limit_side(e);
        if(side == 2) {
            c->why = "given: limit(f, x, a)";
            return NULL;
        }
        laws_in(c, ast_ChildGet(e, 0), x);
        return as_limits(c, ast_ChildGet(e, 0), x, ast_ChildGet(e, 2), side);
    }
    if(e->type != NODE_OPERATOR)
        return ast_Copy(e);
    out = ast_MakeOperator(optype(e));
    if(out == NULL)
        return NULL;
    for(child = e->op.operator.base; child != NULL; child = child->next) {
        k = expand_target(c, child);
        if(k == NULL) {
            ast_Cleanup(out);
            return NULL;
        }
        ast_ChildAppend(out, k);
    }
    return out;
}

/*e with each limit( of a letter replaced by its value*/
static pcas_ast_t *put_values(lim_t *c, pcas_ast_t *e) {
    pcas_ast_t *out, *k;
    pcas_ast_t *child;
    int i;

    if(c->why != NULL)
        return NULL;
    if(isoptype(e, OP_LIMIT)) {
        pcas_ast_t *f = ast_ChildGet(e, 0), *at = ast_ChildGet(e, 2);

        i = f != NULL && at != NULL && f->type == NODE_SYMBOL ? fact_of(c, f->op.symbol, at, limit_side(e)) : -1;
        if(i < 0) {
            c->why = "undetermined";
            return NULL;
        }
        return ast_Copy(c->value[i]);
    }
    if(e->type != NODE_OPERATOR)
        return ast_Copy(e);
    out = ast_MakeOperator(optype(e));
    if(out == NULL)
        return NULL;
    for(child = e->op.operator.base; child != NULL; child = child->next) {
        k = put_values(c, child);
        if(k == NULL) {
            ast_Cleanup(out);
            return NULL;
        }
        ast_ChildAppend(out, k);
    }
    return out;
}

/*a division by 0 or 0 to a negative power in e once worked out: no limit law holds there*/
static void check_bottoms(const char **why, pcas_ast_t *e) {
    pcas_ast_t *b = NULL, *x;
    pcas_ast_t *k;
    bool bottom = false;

    if(*why != NULL || e->type != NODE_OPERATOR)
        return;
    if(optype(e) == OP_DIV) {
        b = ast_Copy(ast_ChildGet(e, 1));
        bottom = true;
    } else if(optype(e) == OP_POW) {
        x = ast_Copy(ast_ChildGet(e, 1)); /*-1 can come as a product till it's worked out*/
        if(x != NULL) {
            simplify(x, SIMP_ALL);
            if(x->type == NODE_NUMBER && mp_rat_compare_zero(x->op.num) < 0) {
                b = ast_Copy(ast_ChildGet(e, 0));
                bottom = true;
            }
            ast_Cleanup(x);
        }
    }
    if(bottom && b != NULL) {
        simplify(b, SIMP_ALL);
        if(is_ast_int(b, 0))
            *why = optype(e) == OP_DIV ? "quotient: bottom 0" : "power: base 0";
    }
    ast_Cleanup(b);
    for(k = e->op.operator.base; k != NULL && *why == NULL; k = k->next)
        check_bottoms(why, k);
}

typedef struct {
    unsigned bit;
    const char *name;
} law_t;

/*what limits and slopes do last: botoms checked, the answer simplified, the page. target, t1 (rules written out) and t2 (values in) stay the caller's. *why says when there's none*/
static pcas_ast_t *finish(const char **why, steps_t *st, pcas_ast_t *target, pcas_ast_t *t1, pcas_ast_t *t2, unsigned laws, const law_t *names, int count) {
    pcas_ast_t *answer = NULL;
    step_t *l;
    int i;

    if(*why == NULL && t2 != NULL)
        check_bottoms(why, t2);
    if(*why == NULL && t2 != NULL) {
        answer = ast_Copy(t2);
        if(answer != NULL)
            simplify(answer, SIMP_ALL);
        if(answer == NULL || pcas_cancelled) {
            ast_Cleanup(answer);
            answer = NULL;
            *why = pcas_oom ? "no memory" : "break";
        } else if(st != NULL) {
            if((l = steps_expr(st, ast_Copy(target))) != NULL) {
                l->as_is = true;
                for(i = 0; i < count; i++)
                    if(laws & names[i].bit)
                        steps_rule(l, names[i].name);
            }
            if(!steps_same(target, t1) && (l = steps_expr(st, ast_Copy(t1))) != NULL)
                l->as_is = true;
            if(!steps_same(t1, t2) && (l = steps_expr(st, ast_Copy(t2))) != NULL)
                l->as_is = true;
            if(!steps_same(t2, answer))
                steps_expr(st, ast_Copy(answer));
        }
    } else if(*why == NULL) {
        *why = pcas_oom ? "no memory" : "undetermined";
    }
    return answer;
}

static const law_t law_names[] = {
    { LAW_SUM, "sum" }, { LAW_MULTIPLE, "constant multiple" }, { LAW_PRODUCT, "product" }, { LAW_QUOTIENT, "quotient" },
    { LAW_POWER, "power" }, { LAW_ROOT, "root" }
};

static pcas_ast_t *given_limits(pcas_ast_t **lhs, pcas_ast_t **rhs, int n, pcas_ast_t *target, steps_t *st, const char **why) {
    lim_t c;
    pcas_ast_t *t1 = NULL, *t2 = NULL, *answer = NULL, *f;
    int i, j;

    c.n = 0;
    c.why = NULL;
    c.laws = 0;
    if(n > GIVEN_FACTS)
        c.why = "given: 8 facts";
    for(i = 0; i < n && c.why == NULL; i++) {
        f = isoptype(lhs[i], OP_LIMIT) ? ast_ChildGet(lhs[i], 0) : NULL;
        if(f == NULL || f->type != NODE_SYMBOL || ast_ChildGet(lhs[i], 2) == NULL || ast_ChildGet(lhs[i], 1)->type != NODE_SYMBOL || has_operator(rhs[i], OP_LIMIT)
           || limit_side(lhs[i]) == 2 || f->op.symbol == ast_ChildGet(lhs[i], 1)->op.symbol
           || f->op.symbol == SYM_PI || f->op.symbol == SYM_EULER || f->op.symbol == SYM_IMAG || f->op.symbol == SYM_INF || f->op.symbol == SYM_DNE) {
            c.why = "facts: limit = value";
        } else if(inf_sign(rhs[i]) != 0 || has_symbol(rhs[i], SYM_DNE)) {
            c.why = "given: finite limits";
        } else if((j = fact_of(&c, f->op.symbol, ast_ChildGet(lhs[i], 2), limit_side(lhs[i]))) >= 0) {
            if(!steps_same(rhs[i], c.value[j]))
                c.why = "facts: two values, one limit";
        } else {
            c.sym[c.n] = f->op.symbol;
            c.at[c.n] = ast_ChildGet(lhs[i], 2);
            c.side[c.n] = limit_side(lhs[i]);
            c.value[c.n] = rhs[i];
            c.n++;
        }
    }
    if(c.why == NULL)
        t1 = expand_target(&c, target);
    if(c.why == NULL && t1 != NULL)
        t2 = put_values(&c, t1);
    answer = finish(&c.why, st, target, t1, t2, c.laws, law_names, (int)(sizeof law_names / sizeof law_names[0]));
    ast_Cleanup(t1);
    ast_Cleanup(t2);
    if(why != NULL)
        *why = c.why;
    return answer;
}

/*values and slopes at a point: facts f(a) = v and deriv(f,x,a) = v for the letters f, g, h, a target with deriv( of an expression of them,
sums, numbers times, products, quotients, powers of a number and f(g(x)) put together*/

typedef struct {
    Symbol sym[GIVEN_FACTS];
    int order[GIVEN_FACTS]; /*0 the value, 1 the slope*/
    pcas_ast_t *at[GIVEN_FACTS], *value[GIVEN_FACTS];
    int n;
    const char *why;
    unsigned laws;
} dv_t;

enum { LAW_CHAIN = 64 };

static bool fn_letter(pcas_ast_t *e) {
    return e->type == NODE_SYMBOL && (e->op.symbol == 'F' || e->op.symbol == 'G' || e->op.symbol == 'H');
}

/*what the parser made of f(u), max(F, u), written as the node it means*/
static void max_to_apply(pcas_ast_t *e) {
    pcas_ast_t *k;

    if(e->type != NODE_OPERATOR)
        return;
    if(optype(e) == OP_MAX && ast_ChildLength(e) == 2 && fn_letter(ast_ChildGet(e, 0)))
        optype(e) = OP_APPLY;
    for(k = e->op.operator.base; k != NULL; k = k->next)
        max_to_apply(k);
}

/*f(x) with x the integration letter (the textbook form) as plain f, everywhere under e*/
static bool is_f_of(pcas_ast_t *k, pcas_ast_t *var) {
    return k->type == NODE_OPERATOR && optype(k) == OP_APPLY && ast_ChildLength(k) == 2 && fn_letter(ast_ChildGet(k, 0))
           && ast_ChildGet(k, 1)->type == NODE_SYMBOL && ast_ChildGet(k, 1)->op.symbol == var->op.symbol;
}

static void plain_f(pcas_ast_t *parent, pcas_ast_t *var) {
    LSIZE i, n = ast_ChildLength(parent);

    for(i = 0; i < n; i++) {
        pcas_ast_t *k = ast_ChildGet(parent, i);

        if(is_f_of(k, var)) {
            pcas_ast_t *letter = ast_Copy(ast_ChildGet(k, 0));

            if(letter == NULL)
                return;
            ast_ChildRemoveIndex(parent, i);
            ast_Cleanup(k);
            ast_ChildInsert(parent, letter, i);
        } else if(k->type == NODE_OPERATOR) {
            plain_f(k, var);
        }
    }
}

static void plain_f_all(pcas_ast_t *e) {
    pcas_ast_t *k;

    if(e->type != NODE_OPERATOR)
        return;
    if((optype(e) == OP_INTEGRAL || optype(e) == OP_LIMIT) && ast_ChildLength(e) >= 2 && ast_ChildGet(e, 1)->type == NODE_SYMBOL)
        plain_f(e, ast_ChildGet(e, 1));
    for(k = e->op.operator.base; k != NULL; k = k->next)
        plain_f_all(k);
}

static bool varies(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *k;

    if(e->type == NODE_SYMBOL)
        return e->op.symbol == var->op.symbol || fn_letter(e);
    if(e->type != NODE_OPERATOR)
        return false;
    if(optype(e) == OP_APPLY)
        return true;
    for(k = e->op.operator.base; k != NULL; k = k->next)
        if(varies(k, var))
            return true;
    return false;
}

/*e with x written as the point, a letter on its own (f meaning f(x)) as f(point)*/
static pcas_ast_t *at_point(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *at) {
    pcas_ast_t *out, *k, *child;

    if(e->type == NODE_SYMBOL) {
        if(e->op.symbol == var->op.symbol)
            return ast_Copy(at);
        if(fn_letter(e)) {
            out = ast_MakeOperator(OP_APPLY);
            if(out == NULL)
                return NULL;
            ast_ChildAppend(out, ast_Copy(e));
            ast_ChildAppend(out, ast_Copy(at));
            return out;
        }
        return ast_Copy(e);
    }
    if(e->type != NODE_OPERATOR)
        return ast_Copy(e);
    out = ast_MakeOperator(optype(e));
    if(out == NULL)
        return NULL;
    for(child = e->op.operator.base; child != NULL; child = child->next) {
        if(optype(e) == OP_APPLY && child == e->op.operator.base) { /*the letter stays*/
            k = ast_Copy(child);
        } else {
            k = at_point(child, var, at);
        }
        if(k == NULL) {
            ast_Cleanup(out);
            return NULL;
        }
        ast_ChildAppend(out, k);
    }
    return out;
}

/*f'(u): the slope of the letter's function at u*/
static pcas_ast_t *slope_atom(pcas_ast_t *letter, pcas_ast_t *var, pcas_ast_t *u) {
    pcas_ast_t *call = ast_MakeOperator(OP_APPLY), *out = ast_MakeOperator(OP_DERIV);

    if(call == NULL || out == NULL) {
        ast_Cleanup(call);
        ast_Cleanup(out);
        ast_Cleanup(u);
        return NULL;
    }
    ast_ChildAppend(call, ast_Copy(letter));
    ast_ChildAppend(call, ast_Copy(var));
    ast_ChildAppend(out, call);
    ast_ChildAppend(out, ast_Copy(var));
    ast_ChildAppend(out, u);
    return out;
}

/*NULL is a zero, so a product with one is NULL, a sum skips them. takes its arguments*/
static pcas_ast_t *dprod(pcas_ast_t *a, pcas_ast_t *b) {
    if(a == NULL || b == NULL) {
        ast_Cleanup(a);
        ast_Cleanup(b);
        return NULL;
    }
    if(is_ast_int(a, 1)) {
        ast_Cleanup(a);
        return b;
    }
    if(is_ast_int(b, 1)) {
        ast_Cleanup(b);
        return a;
    }
    return ast_MakeBinary(OP_MULT, a, b);
}

/*a sum of terms, a NULL one is a zero. takes both*/
static pcas_ast_t *dsum(pcas_ast_t *sum, pcas_ast_t *part) {
    if(part == NULL)
        return sum;
    if(sum == NULL)
        return part;
    if(isoptype(sum, OP_ADD)) {
        ast_ChildAppend(sum, part);
        return sum;
    }
    return ast_MakeBinary(OP_ADD, sum, part);
}

/*the derivative of e at the point as a tree over f(u) and f'(u), NULL for 0. c->why set when e has something else in it*/
static pcas_ast_t *slope_of_at(dv_t *c, pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *at) {
    pcas_ast_t *k, *sum = NULL, *part, *u, *other, *top, *low, *base, *power;
    pcas_ast_t *n, *d;
    int varying = 0, i, j;

    if(c->why != NULL || !varies(e, var))
        return NULL;
    if(e->type == NODE_SYMBOL) {
        if(e->op.symbol == var->op.symbol)
            return ast_MakeInt(1);
        return slope_atom(e, var, ast_Copy(at));
    }
    switch(optype(e)) {
    case OP_APPLY:
        u = ast_ChildGet(e, 1);
        if(u->type == NODE_SYMBOL && u->op.symbol == var->op.symbol)
            return slope_atom(ast_ChildGet(e, 0), var, ast_Copy(at));
        c->laws |= LAW_CHAIN;
        return dprod(slope_atom(ast_ChildGet(e, 0), var, at_point(u, var, at)), slope_of_at(c, u, var, at));
    case OP_ADD:
        c->laws |= LAW_SUM;
        for(k = e->op.operator.base; k != NULL; k = k->next)
            sum = dsum(sum, slope_of_at(c, k, var, at));
        return sum;
    case OP_MULT:
        for(k = e->op.operator.base; k != NULL; k = k->next)
            if(varies(k, var))
                varying++;
        c->laws |= varying > 1 ? LAW_PRODUCT : LAW_MULTIPLE;
        for(i = 0, k = e->op.operator.base; k != NULL; k = k->next, i++) {
            if(!varies(k, var))
                continue;
            part = slope_of_at(c, k, var, at);
            for(j = 0, other = e->op.operator.base; other != NULL && part != NULL; other = other->next, j++)
                if(j != i)
                    part = dprod(part, at_point(other, var, at));
            sum = dsum(sum, part);
        }
        return sum;
    case OP_DIV:
        n = ast_ChildGet(e, 0);
        d = ast_ChildGet(e, 1);
        if(!varies(d, var)) {
            c->laws |= LAW_MULTIPLE;
            part = slope_of_at(c, n, var, at);
            return part == NULL ? NULL : ast_MakeBinary(OP_DIV, part, at_point(d, var, at));
        }
        c->laws |= LAW_QUOTIENT;
        top = dprod(slope_of_at(c, n, var, at), at_point(d, var, at));
        low = dprod(at_point(n, var, at), slope_of_at(c, d, var, at));
        if(low != NULL)
            low = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), low);
        top = dsum(top, low);
        if(top == NULL)
            return NULL;
        return ast_MakeBinary(OP_DIV, top, ast_MakeBinary(OP_POW, at_point(d, var, at), ast_MakeInt(2)));
    case OP_POW:
        if(varies(ast_ChildGet(e, 1), var)) {
            c->why = "given: derivative rules only";
            return NULL;
        }
        c->laws |= LAW_POWER;
        base = ast_ChildGet(e, 0);
        part = slope_of_at(c, base, var, at);
        if(part == NULL)
            return NULL;
        power = ast_MakeBinary(OP_ADD, ast_Copy(ast_ChildGet(e, 1)), ast_MakeInt(-1));
        if(power != NULL)
            simplify(power, SIMP_ALL);
        part = dprod(part, ast_MakeBinary(OP_POW, at_point(base, var, at), power));
        return part == NULL ? NULL : dprod(ast_Copy(ast_ChildGet(e, 1)), part);
    default:
        c->why = "given: derivative rules only";
        return NULL;
    }
}

/*the fact for the letter's value or slope at pt, -1 for none. points compare simpified (1+1 is 2)*/
static int dfact(dv_t *c, Symbol sym, int order, pcas_ast_t *pt) {
    pcas_ast_t *want = ast_Copy(pt), *have;
    int i, found = -1;

    if(want == NULL)
        return -1;
    simplify(want, SIMP_ALL);
    for(i = 0; i < c->n && found < 0 && !pcas_cancelled; i++) {
        if(c->sym[i] != sym || c->order[i] != order)
            continue;
        have = ast_Copy(c->at[i]);
        if(have != NULL) {
            simplify(have, SIMP_ALL);
            if(steps_same(want, have))
                found = i;
        }
        ast_Cleanup(have);
    }
    ast_Cleanup(want);
    return found;
}

/*the target with each deriv( written out at its point*/
static pcas_ast_t *expand_derivs(dv_t *c, pcas_ast_t *e) {
    pcas_ast_t *out, *k, *child, *var;

    if(c->why != NULL)
        return NULL;
    if(isoptype(e, OP_DERIV)) {
        var = ast_ChildGet(e, 1);
        if(var == NULL || var->type != NODE_SYMBOL || ast_ChildGet(e, 2) == NULL) {
            c->why = "given: deriv(f, x, a)";
            return NULL;
        }
        out = slope_of_at(c, ast_ChildGet(e, 0), var, ast_ChildGet(e, 2));
        return out != NULL ? out : (c->why == NULL && !pcas_cancelled ? ast_MakeInt(0) : NULL);
    }
    if(e->type != NODE_OPERATOR)
        return ast_Copy(e);
    out = ast_MakeOperator(optype(e));
    if(out == NULL)
        return NULL;
    for(child = e->op.operator.base; child != NULL; child = child->next) {
        k = expand_derivs(c, child);
        if(k == NULL) {
            ast_Cleanup(out);
            return NULL;
        }
        ast_ChildAppend(out, k);
    }
    return out;
}

/*e with every f(u) and f'(u) replaced by its fact*/
static pcas_ast_t *put_facts(dv_t *c, pcas_ast_t *e) {
    pcas_ast_t *out, *k, *child, *u, *f;
    int i, order = -1;

    if(c->why != NULL)
        return NULL;
    if(isoptype(e, OP_APPLY) || isoptype(e, OP_DERIV)) {
        if(isoptype(e, OP_DERIV)) {
            f = ast_ChildGet(e, 0);
            order = 1;
            u = ast_ChildGet(e, 2);
            if(!isoptype(f, OP_APPLY)) {
                c->why = "given: derivative rules only";
                return NULL;
            }
            f = ast_ChildGet(f, 0);
        } else {
            f = ast_ChildGet(e, 0);
            order = 0;
            u = ast_ChildGet(e, 1);
        }
        k = put_facts(c, u);
        if(k == NULL)
            return NULL;
        simplify(k, SIMP_ALL);
        i = dfact(c, f->op.symbol, order, k);
        ast_Cleanup(k);
        if(i < 0) {
            c->why = pcas_cancelled ? (pcas_oom ? "no memory" : "break") : "undetermined";
            return NULL;
        }
        return ast_Copy(c->value[i]);
    }
    if(e->type != NODE_OPERATOR)
        return ast_Copy(e);
    out = ast_MakeOperator(optype(e));
    if(out == NULL)
        return NULL;
    for(child = e->op.operator.base; child != NULL; child = child->next) {
        k = put_facts(c, child);
        if(k == NULL) {
            ast_Cleanup(out);
            return NULL;
        }
        ast_ChildAppend(out, k);
    }
    return out;
}

static const law_t deriv_names[] = {
    { LAW_SUM, "sum rule" }, { LAW_MULTIPLE, "constant multiple" }, { LAW_PRODUCT, "product rule" }, { LAW_QUOTIENT, "quotient rule" },
    { LAW_POWER, "power rule" }, { LAW_CHAIN, "chain rule" }
};

static pcas_ast_t *given_derivs(pcas_ast_t **lhs, pcas_ast_t **rhs, int n, pcas_ast_t *target, steps_t *st, const char **why) {
    dv_t c;
    pcas_ast_t *t1 = NULL, *t2 = NULL, *answer = NULL, *f, *at;
    int i, order, j;

    c.n = 0;
    c.why = NULL;
    c.laws = 0;
    if(n > GIVEN_FACTS)
        c.why = "given: 8 facts";
    for(i = 0; i < n && c.why == NULL; i++) {
        f = lhs[i];
        if(isoptype(f, OP_APPLY)) {
            order = 0;
            at = ast_ChildGet(f, 1);
            f = ast_ChildGet(f, 0);
        } else if(isoptype(f, OP_DERIV) && ast_ChildGet(f, 1) != NULL && ast_ChildGet(f, 1)->type == NODE_SYMBOL && ast_ChildGet(f, 2) != NULL
                  && (fn_letter(ast_ChildGet(f, 0)) || (isoptype(ast_ChildGet(f, 0), OP_APPLY) && fn_letter(ast_ChildGet(ast_ChildGet(f, 0), 0))))) {
            order = 1;
            at = ast_ChildGet(f, 2);
            f = ast_ChildGet(f, 0);
            if(isoptype(f, OP_APPLY))
                f = ast_ChildGet(f, 0);
        } else {
            f = NULL;
            at = NULL;
            order = 0;
        }
        if(f == NULL || has_operator(rhs[i], OP_APPLY) || has_operator(rhs[i], OP_DERIV)) {
            c.why = "facts: f(a) = value";
        } else if(inf_sign(rhs[i]) != 0 || has_symbol(rhs[i], SYM_DNE)) {
            c.why = "given: finite values";
        } else if((j = dfact(&c, f->op.symbol, order, at)) >= 0) {
            if(!steps_same(c.value[j], rhs[i]))
                c.why = "facts: two values, one point";
        } else {
            c.sym[c.n] = f->op.symbol;
            c.order[c.n] = order;
            c.at[c.n] = at;
            c.value[c.n] = rhs[i];
            c.n++;
        }
    }
    if(c.why == NULL)
        t1 = expand_derivs(&c, target);
    if(pcas_cancelled && c.why == NULL) /*oom leaves a node with no children in the tree*/
        c.why = pcas_oom ? "no memory" : "break";
    if(c.why == NULL && t1 != NULL)
        t2 = put_facts(&c, t1);
    if(pcas_cancelled && c.why == NULL)
        c.why = pcas_oom ? "no memory" : "break";
    answer = finish(&c.why, st, target, t1, t2, c.laws, deriv_names, (int)(sizeof deriv_names / sizeof deriv_names[0]));
    ast_Cleanup(t1);
    ast_Cleanup(t2);
    if(why != NULL)
        *why = c.why;
    return answer;
}

pcas_ast_t *given_solve(pcas_ast_t **lhs, pcas_ast_t **rhs, int n, pcas_ast_t *target, steps_t *st, const char **why) {
    bool ints = has_integral(target), lims = has_operator(target, OP_LIMIT), ders;
    int i;

    for(i = 0; i < n; i++) {
        max_to_apply(lhs[i]);
        max_to_apply(rhs[i]);
    }
    max_to_apply(target);
    for(i = 0; i < n; i++) {
        plain_f_all(lhs[i]);
        plain_f_all(rhs[i]);
    }
    plain_f_all(target);
    ders = has_operator(target, OP_DERIV) || has_operator(target, OP_APPLY);
    for(i = 0; i < n; i++) {
        ints = ints || has_integral(lhs[i]);
        lims = lims || has_operator(lhs[i], OP_LIMIT);
        ders = ders || has_operator(lhs[i], OP_DERIV) || has_operator(lhs[i], OP_APPLY);
    }
    if((ints ? 1 : 0) + (lims ? 1 : 0) + (ders ? 1 : 0) > 1) {
        *why = "given: one kind of fact";
        return NULL;
    }
    if(ders)
        return given_derivs(lhs, rhs, n, target, st, why);
    if(lims)
        return given_limits(lhs, rhs, n, target, st, why);
    if(ints)
        return given_integrals(lhs, rhs, n, target, st, why);
    *why = "given: integral, limit or slope facts";
    return NULL;
}

#endif
