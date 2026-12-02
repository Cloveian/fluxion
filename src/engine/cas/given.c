/*Fluxion: given(), answers from facts about a function nobody wrote down. not in upstream PineappleCAS.*/

#include "given.h"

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

pcas_ast_t *given_integrals(pcas_ast_t **lhs, pcas_ast_t **rhs, int n, pcas_ast_t *target, steps_t *st, const char **why) {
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
        c.why = "given: 6 facts";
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
