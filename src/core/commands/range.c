#ifndef FLX_NO_RANGE

#include "core/commands/range.h"

#include "core/core.h"
#include "core/commands/ineq.h"
#include "core/commands/calc1.h"
#include "core/args.h"
#include "core/numval.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/cas/cas.h"

/*
    range(f [,x]), in pieces. domain() and
    asym() cut the x line wherever f stops being continuous (a bound, a hole, a
    vertical asymptote), and on each piece the y values run between the biggest
    and smallest of what f hits (turning points from f' = 0, closed ends) and
    what it only heads towards (open ends, a hole's missing value, a horizontal
    asymptote, +-infinity). heading towards is found by poking f with numbers
    closer and closer, the values themselves stay exact where they can
*/

#define CUTS_MAX (3 * SOLVE_MAX + 2)
#define YS_MAX (SOLVE_MAX + 2)

enum { CUT_CLOSED, CUT_OPEN, CUT_VERT, CUT_HOLE };

typedef struct {
    pcas_ast_t *at;
    float x;
    int kind;
} cut_t;

/* a y value on a piece. inf is -1 or 1 for -+infinity (then v is NULL), hit
   says f gets there and doesn't just head towards it */
typedef struct {
    pcas_ast_t *v;
    float y;
    int inf;
    bool hit;
} yval_t;

/* the float of an exact value, on a copy so the exact one stays exact */
static bool decimal(pcas_ast_t *v, float *y) {
    pcas_ast_t *d = ast_Copy(v);
    bool ok;

    approx(d);
    simplify(d, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
    ok = num_float(d, y) && isfinite(*y);
    ast_Cleanup(d);
    return ok;
}

/* f at an exact x, simplified. NULL when it isn't a finite plain number (a hole
   in the original f, use the cancelled one for those) */
static pcas_ast_t *f_exact(pcas_ast_t *f, Symbol var, pcas_ast_t *x, float *y) {
    pcas_ast_t *e = ast_Copy(f), *sym = ast_MakeSymbol(var);

    substitute(e, sym, x);
    simplify(e, SIMP_ALL);
    ast_Cleanup(sym);
    if(!decimal(e, y)) {
        ast_Cleanup(e);
        return NULL;
    }
    return e;
}

/* which way f goes next to x on side s (-1 left, 1 right): 1 or -1 when it
   blows up that way, 0 when it settles, 2 when it can't tell. three pokes, each
   ten times closer. something smooth that settles changes about 10x less each
   poke, so steps that don't fade mean it blows up (ln(x) at 0 only grows by 2.3
   a poke, 1/x by 10x) */
static int blows_up(pcas_ast_t *f, Symbol var, float x, int s) {
    float a = num_at(f, var, x + s * 1e-2F), b = num_at(f, var, x + s * 1e-3F), c = num_at(f, var, x + s * 1e-4F);
    float d1 = fabsf(b) - fabsf(a), d2 = fabsf(c) - fabsf(b);

    if(isnan(a) || isnan(b) || isnan(c))
        return 2;
    if(d1 > 0 && d2 >= d1 / 2 && (c > 0) == (b > 0))
        return c > 0 ? 1 : -1;
    return 0;
}

/* f' = 0, real roots into xs. SOLVE_UNKNOWN when solve gives up */
static int turning(pcas_ast_t *f, Symbol var, pcas_ast_t **xs) {
    pcas_ast_t *d = ast_MakeOperator(OP_DERIV);
    int n;

    ast_ChildAppend(d, ast_Copy(f));
    ast_ChildAppend(d, ast_MakeSymbol(var));
    ast_ChildAppend(d, ast_MakeSymbol(var));
    simplify(d, SIMP_ALL);
    n = solve(d, var, xs);
    if(n >= 0 && !pcas_cancelled)
        n = calc1_add_holes(f, d, var, xs, n); /* |x| turns at 0 */
    ast_Cleanup(d);
    return n;
}

/* an interval of y, lo/hi NULL for -+infinity. the trees are owned */
typedef struct {
    pcas_ast_t *lo, *hi;
    float ylo, yhi;
    bool lo_in, hi_in;
} span_t;

/* |f| keeps growing at p, q, r (each double the last x), steps not fading. a 1/x tail halves its step, 1/sqrt(x) is 0.7, log keeps 1 */
static bool growing(float p, float q, float r) {
    float d1 = fabsf(q) - fabsf(p), d2 = fabsf(r) - fabsf(q);

    return !isnan(p) && !isnan(q) && !isnan(r) && d1 > 0 && d2 >= d1 * 0.75F && (r > 0) == (q > 0);
}

/* e^(x^2) is past a float at far itself, so the same look at 0.3 and 0.1 of it. 1 / -1 when |f| runs off, 0 when not */
static int far_growth(pcas_ast_t *f, Symbol var, float far) {
    static const float scale[2] = { 0.3F, 0.1F };
    int i;

    for(i = 0; i < 2; i++) {
        float p = num_at(f, var, far * scale[i]), q = num_at(f, var, 2 * far * scale[i]), r = num_at(f, var, 4 * far * scale[i]);

        if(growing(p, q, r) && fabsf(r) > 1e3F)
            return r > 0 ? 1 : -1;
    }
    return 0;
}

/* what f does at one end of a piece, added to ys. side is which way the piece
   is from the cut (1 = the piece is to the right). x NULL for the far end out at
   -+infinity, far is a number past every cut and turning point on that side.
   false when it can't tell */
static bool end_of(pcas_ast_t *f, pcas_ast_t *flat, Symbol var, const asym_t *a, const cut_t *cut,
                   int side, float far, yval_t *ys, int *n) {
    yval_t *y = &ys[*n];

    y->v = NULL;
    y->inf = 0;
    y->hit = false;
    if(cut == NULL) {
        /* off to infinity when |f| keeps growing and the steps don't fade. log and
           sqrt grow slowly but steadily, 1 - 1/x fades by 10x a step (and has its
           asymptote anyway). doubling, not 10x, so e^x doesn't overflow a float */
        float p = num_at(f, var, far), q = num_at(f, var, 2 * far), r = num_at(f, var, 4 * far);
        float d1 = fabsf(q) - fabsf(p);
        int g = isnan(p) ? far_growth(f, var, far) : 0;
        pcas_ast_t *end = a->horiz != NULL ? a->horiz : far < 0 ? a->left : a->right; /* atan heads for -pi/2 one way and pi/2 the other */

        if(end != NULL) { /* only heads there out at the end, so hit stays false. a turning point can still land on it */
            if(!decimal(end, &y->y))
                return false;
            y->v = ast_Copy(end);
        } else if(growing(p, q, r)) {
            y->inf = r > 0 ? 1 : -1;
        } else if(!isnan(p) && ((isnan(q) && fabsf(p) > 1e6F) || (!isnan(q) && isnan(r) && d1 > 0 && fabsf(q) > 100 * fabsf(p)))) { /* e^x + e^-x, 4 * far is past what a float evaluates after a hundredfold step. e^(2x) at 2 * far already is */
            y->inf = (isnan(q) ? p : q) > 0 ? 1 : -1;
        } else if(g != 0) {
            y->inf = g;
        } else if(!isnan(r) && fabsf(r) < 1e-4F && fabsf(r) < fabsf(q) && fabsf(q) < fabsf(p)) {
            /* dying off to 0, e^x on the left. asym has these as left / right, only horiz is read here */
            y->v = ast_MakeInt(0);
            y->y = 0;
        } else {
            return false;
        }
    } else if(cut->kind == CUT_CLOSED) {
        if((y->v = f_exact(f, var, cut->at, &y->y)) == NULL)
            return false;
        y->hit = true;
    } else if(cut->kind == CUT_HOLE) {
        /* the cancelled f fills the hole in, that's the value it heads for */
        if((y->v = f_exact(flat, var, cut->at, &y->y)) == NULL)
            return false;
    } else {
        int b = blows_up(f, var, cut->x, side);

        if(b != 1 && b != -1)
            return false; /* an open bound that settles, log(x)/x style. not worth it yet */
        y->inf = b;
    }
    (*n)++;
    return true;
}

/* a below b, with -+infinity at the ends */
static bool below(const yval_t *a, const yval_t *b) {
    if(a->inf != b->inf)
        return a->inf < b->inf;
    return a->inf == 0 && a->y < b->y;
}

static bool same_y(float a, float b) {
    return fabsf(a - b) <= 1e-5F * (fabsf(a) > 1 ? fabsf(a) : 1);
}

/* the y values on the piece between cuts l and r (NULL for out to -+infinity):
   both ends, and the turning points that land inside. it's all one continuous
   stretch, so it hits everything between its lowest and highest. an extreme
   counts as in when something actually hits it, only heading there leaves it
   open. false when an end can't be told */
static bool piece_span(pcas_ast_t *f, pcas_ast_t *flat, Symbol var, const asym_t *a, const cut_t *l,
                       const cut_t *r, pcas_ast_t **xs, const float *xf, int nx, float far, span_t *out) {
    yval_t ys[YS_MAX];
    int n = 0, i, lo = 0, hi = 0;
    bool ok;

    ok = end_of(f, flat, var, a, l, 1, -far, ys, &n) && end_of(f, flat, var, a, r, -1, far, ys, &n);
    for(i = 0; ok && i < nx && n < YS_MAX; i++) {
        if((l != NULL && xf[i] <= l->x) || (r != NULL && xf[i] >= r->x))
            continue;
        ys[n].inf = 0;
        ys[n].hit = true;
        if((ys[n].v = f_exact(f, var, xs[i], &ys[n].y)) == NULL)
            ok = false;
        else
            n++;
    }

    if(ok) {
        for(i = 1; i < n; i++) {
            if(below(&ys[i], &ys[lo]))
                lo = i;
            if(below(&ys[hi], &ys[i]))
                hi = i;
        }
        ok = ys[lo].inf <= 0 && ys[hi].inf >= 0; /* both ends off to the same infinity isn't a piece */
    }
    if(ok) {
        out->lo = ys[lo].inf ? NULL : ast_Copy(ys[lo].v);
        out->hi = ys[hi].inf ? NULL : ast_Copy(ys[hi].v);
        out->ylo = ys[lo].inf ? -INFINITY : ys[lo].y;
        out->yhi = ys[hi].inf ? INFINITY : ys[hi].y;
        out->lo_in = out->hi_in = false;
        for(i = 0; i < n; i++) {
            if(ys[i].inf || !ys[i].hit)
                continue;
            out->lo_in |= out->lo != NULL && same_y(ys[i].y, out->ylo);
            out->hi_in |= out->hi != NULL && same_y(ys[i].y, out->yhi);
        }
    }

    for(i = 0; i < n; i++)
        if(ys[i].v != NULL)
            ast_Cleanup(ys[i].v);
    return ok;
}

static int by_lo(const void *a, const void *b) {
    float x = ((const span_t *)a)->ylo, y = ((const span_t *)b)->ylo;

    return x < y ? -1 : x > y;
}

static void span_free(span_t *s) {
    if(s->lo != NULL)
        ast_Cleanup(s->lo);
    if(s->hi != NULL)
        ast_Cleanup(s->hi);
}

/* the pieces' spans as one answer. two spans that overlap, or touch with the
   point in one of them, become one. 1/x touches at 0 with 0 in neither, so that
   stays y < 0 or y > 0 */
static ans_t *union_ans(span_t *s, int n, bool partial) {
    ans_t *col = ans_col(0);
    int i, k = 0;

    qsort(s, (size_t)n, sizeof *s, by_lo);
    for(i = 1; i < n; i++) {
        span_t *cur = &s[k];
        bool meet = cur->hi != NULL && same_y(s[i].ylo, cur->yhi);
        bool overlap = s[i].ylo < cur->yhi && !meet;

        if(overlap || (meet && (cur->hi_in || s[i].lo_in))) {
            if(s[i].hi == NULL || (cur->hi != NULL && s[i].yhi > cur->yhi && !same_y(s[i].yhi, cur->yhi))) {
                if(cur->hi != NULL)
                    ast_Cleanup(cur->hi);
                cur->hi = s[i].hi;
                cur->yhi = s[i].yhi;
                cur->hi_in = s[i].hi_in;
                s[i].hi = NULL;
            } else if(cur->hi != NULL && same_y(s[i].yhi, cur->yhi)) {
                cur->hi_in |= s[i].hi_in;
            }
            if(s[i].lo != NULL && cur->lo != NULL && same_y(s[i].ylo, cur->ylo))
                cur->lo_in |= s[i].lo_in;
            span_free(&s[i]);
        } else {
            s[++k] = s[i];
        }
    }
    n = k + 1;

    for(i = 0; i < n; i++) {
        if(i > 0)
            ans_add(col, ans_text("or", 0));
        if(s[i].lo == NULL && s[i].hi == NULL)
            ans_add(col, ans_text("all reals", 0));
        else if(s[i].lo != NULL && s[i].hi != NULL && same_y(s[i].ylo, s[i].yhi))
            ans_add(col, ineq_row('y', s[i].lo, true, s[i].lo, true)); /* a constant, y = c */
        else
            ans_add(col, ineq_row('y', s[i].lo, s[i].lo_in, s[i].hi, s[i].hi_in));
    }
    if(partial)
        ans_add(col, ans_text("(and maybe more)", 0));
    for(i = 0; i < n; i++)
        span_free(&s[i]);
    return col;
}

static int by_cut(const void *a, const void *b) {
    float x = ((const cut_t *)a)->x, y = ((const cut_t *)b)->x;

    return x < y ? -1 : x > y;
}

/* the part of e (a sum or product) that has var in it, the rest of the factors or terms multiplied or added into *rest (new). NULL when two parts have var */
static pcas_ast_t *with_var(pcas_ast_t *e, Symbol var, pcas_ast_t **rest, OperatorType op) {
    pcas_ast_t *c, *part = NULL;

    *rest = ast_MakeInt(op == OP_MULT ? 1 : 0);
    if(!isoptype(e, op))
        return has_symbol(e, var) ? e : NULL;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
        if(!has_symbol(c, var))
            *rest = ast_MakeBinary(op, *rest, ast_Copy(c));
        else if(part == NULL)
            part = c;
        else
            return NULL;
    }
    return part;
}

/* A sin(u) + B and A cos(u) + B with numbers A and B and u linear: B - |A| to B + |A|, both reached. false for anything else, *s untouched */
static bool wave_span(pcas_ast_t *f, Symbol var, span_t *s) {
    pcas_ast_t *b, *a = NULL, *term, *wave = NULL, *amp;
    double av = 0, bv = 0;
    bool ok = false;

    term = with_var(f, var, &b, OP_ADD);
    if(term != NULL) {
        wave = with_var(term, var, &a, OP_MULT);
        simplify(a, SIMP_ALL);
    }
    simplify(b, SIMP_ALL);
    if(wave != NULL && (isoptype(wave, OP_SIN) || isoptype(wave, OP_COS)) && poly_degree(ast_ChildGet(wave, 0), var, NULL) == 1
       && approx_double(a, &av) && approx_double(b, &bv) && av != 0) {
        amp = av > 0 ? ast_Copy(a) : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a));
        s->lo = ast_MakeBinary(OP_ADD, ast_Copy(b), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(amp)));
        s->hi = ast_MakeBinary(OP_ADD, ast_Copy(b), amp);
        simplify(s->lo, SIMP_ALL);
        simplify(s->hi, SIMP_ALL);
        s->lo_in = s->hi_in = true;
        s->ylo = (float)(bv - fabs(av));
        s->yhi = (float)(bv + fabs(av));
        ok = true;
    }
    ast_Cleanup(a);
    ast_Cleanup(b);
    return ok;
}

/* f at the kth member of a turning point family r(N), as a number and exact. NULL when it isn't a number */
static pcas_ast_t *member_value(pcas_ast_t *f, Symbol var, pcas_ast_t *r, int k, double *y) {
    pcas_ast_t *kn = ast_MakeInt(k), *x = value_at(r, SYM_N, kn), *v = x != NULL ? value_at(f, var, x) : NULL;

    ast_Cleanup(kn);
    ast_Cleanup(x);
    if(v != NULL && !approx_double(v, y)) {
        ast_Cleanup(v);
        v = NULL;
    }
    return v;
}

/* f with no holes or ends anywhere that runs to +inf one way and -inf the other (x + sin(x)): it takes every value in between */
static bool both_infinities(pcas_ast_t *f, Symbol var) {
    pcas_ast_t *inf = ast_MakeSymbol(SYM_INF), *minf = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeSymbol(SYM_INF)), *up, *down;
    domain_t dom;
    bool ok = domain(f, var, &dom);
    int s, t;

    if(ok) {
        ok = !dom.empty && dom.nholes == 0 && dom.lower == NULL && dom.upper == NULL && !dom.partial;
        domain_free(&dom);
    }
    up = ok && inf != NULL ? limit_at(f, var, inf, 0) : NULL;
    down = ok && minf != NULL && up != NULL ? limit_at(f, var, minf, 0) : NULL;
    s = up != NULL ? inf_sign(up) : 0;
    t = down != NULL ? inf_sign(down) : 0;
    ast_Cleanup(up);
    ast_Cleanup(down);
    ast_Cleanup(inf);
    ast_Cleanup(minf);
    return s * t < 0;
}

/* periodic f with no holes (sin(x)cos(x)): lowest and highest f over the members of f' = 0 families, both reached. *s untouched when false */
static bool periodic_span(pcas_ast_t *f, Symbol var, span_t *s) {
    pcas_ast_t *d = derive(f, var, 1), *roots[SOLVE_MAX] = { NULL }, *vals[SOLVE_MAX * 4] = { NULL }, *v;
    double ys[SOLVE_MAX * 4];
    domain_t dom;
    int n, i, k, nv = 0, lo = 0, hi = 0;
    bool ok = d != NULL && !pcas_cancelled && domain(f, var, &dom);

    if(ok) {
        ok = !dom.empty && dom.nholes == 0 && dom.lower == NULL && dom.upper == NULL && !dom.partial;
        domain_free(&dom);
    }
    n = ok ? solve(d, var, roots) : SOLVE_UNKNOWN; /* f' = 0 */
    if(n > 0 && !pcas_cancelled)
        n = calc1_add_holes(f, d, var, roots, n); /* |sin(x)| turns at N pi where f' isn't there */
    ok = ok && n > 0 && n <= SOLVE_MAX;
    for(i = 0; ok && i < n && !pcas_cancelled; i++) {
        ok = has_symbol(roots[i], SYM_N);
        for(k = 0; ok && k < 4; k++) {
            if((v = member_value(f, var, roots[i], k, &ys[nv])) == NULL) {
                ok = false;
            } else if(k >= 2 && fabs(ys[nv] - ys[nv - 2]) > 1e-4 * (1 + fabs(ys[nv]))) { /* not back at the same value two members on, not periodic */
                ast_Cleanup(v);
                ok = false;
            } else {
                vals[nv++] = v;
            }
        }
    }
    for(i = 1; ok && i < nv; i++) {
        if(ys[i] < ys[lo])
            lo = i;
        if(ys[i] > ys[hi])
            hi = i;
    }
    if(ok && ys[hi] - ys[lo] > 1e-9) {
        s->lo = ast_Copy(vals[lo]);
        s->hi = ast_Copy(vals[hi]);
        simplify(s->lo, SIMP_ALL);
        simplify(s->hi, SIMP_ALL);
        s->lo_in = s->hi_in = true;
        s->ylo = (float)ys[lo];
        s->yhi = (float)ys[hi];
    } else {
        ok = false;
    }
    for(i = 0; i < nv; i++)
        ast_Cleanup(vals[i]);
    for(i = 0; i < n && i < SOLVE_MAX; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(d);
    return ok;
}

/* a hole family (pi/2 + pi N) with f running off to -inf at one hole and +inf at the next: f is continuous between them so it takes every value (tan(x)). a thousandth in from each hole, the engine's pi is a float so closer is noise */
static bool pole_to_pole(pcas_ast_t *f, Symbol var) {
    pcas_ast_t *k, *x0, *x1, *at, *v, *eps;
    domain_t d;
    double lo, hi, a, b;
    int i, n;
    bool all = false;

    if(!domain(f, var, &d))
        return false;
    for(i = 0; i < d.nholes && !all && !pcas_cancelled; i++) {
        if(!has_symbol(d.holes[i], SYM_N))
            continue;
        k = ast_MakeInt(0);
        x0 = value_at(d.holes[i], SYM_N, k);
        ast_Cleanup(k);
        k = ast_MakeInt(1);
        x1 = value_at(d.holes[i], SYM_N, k);
        ast_Cleanup(k);
        if(approx_double(x0, &lo) && approx_double(x1, &hi)) {
            if(hi < lo) { /* the family runs down */
                v = x0;
                x0 = x1;
                x1 = v;
            }
            eps = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(1000));
            at = ast_MakeBinary(OP_ADD, ast_Copy(x0), ast_Copy(eps));
            v = value_at(f, var, at);
            ast_Cleanup(at);
            n = v != NULL && approx_double(v, &a) ? 1 : 0;
            ast_Cleanup(v);
            at = ast_MakeBinary(OP_ADD, ast_Copy(x1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), eps));
            v = value_at(f, var, at);
            ast_Cleanup(at);
            n += v != NULL && approx_double(v, &b) ? 1 : 0;
            ast_Cleanup(v);
            all = n == 2 && fabs(a) > 100 && fabs(b) > 100 && a * b < 0;
        }
        ast_Cleanup(x0);
        ast_Cleanup(x1);
    }
    domain_free(&d);
    return all;
}

#define PM 7 /* members of a family looked at, N from -3 to 3 */
#define PMAX (PM * SOLVE_MAX)

/* a hole family's members (N = -3..3) as exact trees in t[*n ...] and floats in x[*n ...]. false when one isn't a number */
static bool hole_members(pcas_ast_t *r, pcas_ast_t **t, double *x, int *n) {
    pcas_ast_t *kn, *at;
    int m;

    for(m = -3; m <= 3; m++) {
        kn = ast_MakeInt(m);
        at = value_at(r, SYM_N, kn);
        ast_Cleanup(kn);
        if(at != NULL && *n < PMAX && approx_double(at, &x[*n]) && fabs(x[*n]) < 1e6) {
            t[(*n)++] = at;
        } else {
            ast_Cleanup(at);
            return false;
        }
    }
    return true;
}

/* periodic f with poles (sec(x), tan(x)^2, 1/(1+sin(x))), the branches in the middle of the holes looked at. +inf at both ends is [lowest f' = 0 value, inf), -inf is (-inf, highest], opposite is all reals. 0 when it can't tell */
static int pole_spans(pcas_ast_t *f, Symbol var, span_t *out, int max) {
    pcas_ast_t *d = derive(f, var, 1), *roots[SOLVE_MAX] = { NULL }, *ht[PMAX] = { NULL }, *rt[PMAX] = { NULL }, *eps, *at, *v, *tmp;
    double hx[PMAX], rx[PMAX], ry[PMAX], a, b, y;
    domain_t dom;
    int nh = 0, nr = 0, n = SOLVE_UNKNOWN, i, j, ns = 0, best;
    bool ok = d != NULL && !pcas_cancelled && domain(f, var, &dom), all = false;

    if(ok) {
        ok = !dom.empty && !dom.partial && dom.lower == NULL && dom.upper == NULL && dom.nholes > 0 && dom.nholes <= 3;
        for(i = 0; ok && i < dom.nholes; i++)
            ok = has_symbol(dom.holes[i], SYM_N) && hole_members(dom.holes[i], ht, hx, &nh);
        domain_free(&dom);
    }
    if(ok)
        n = solve(d, var, roots); /* f' = 0 */
    if(n > 0 && !pcas_cancelled)
        n = calc1_add_holes(f, d, var, roots, n);
    ok = ok && n > 0 && n <= SOLVE_MAX;
    for(i = 0; ok && i < n && !pcas_cancelled; i++) {
        ok = has_symbol(roots[i], SYM_N);
        for(j = 0; ok && j < PM; j++) { /* one member at a time, the root of a pole isn't one to take */
            pcas_ast_t *kn = ast_MakeInt(j - 3), *x = value_at(roots[i], SYM_N, kn);

            ast_Cleanup(kn);
            v = x != NULL ? value_at(f, var, x) : NULL;
            if(v != NULL && nr < PMAX && approx_double(x, &rx[nr]) && approx_double(v, &ry[nr]) && fabs(ry[nr]) < 1e6)
                rt[nr++] = v;
            else
                ast_Cleanup(v);
            ast_Cleanup(x);
        }
    }
    for(i = 1; ok && i < nh; i++) /* holes in order */
        for(j = i; j > 0 && hx[j] < hx[j - 1]; j--) {
            y = hx[j];
            hx[j] = hx[j - 1];
            hx[j - 1] = y;
            tmp = ht[j];
            ht[j] = ht[j - 1];
            ht[j - 1] = tmp;
        }
    eps = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(1000));
    for(i = nh / 3; ok && eps != NULL && i < 2 * nh / 3 && ns < max && !all; i++) {
        if(hx[i + 1] - hx[i] < 1e-6) /* the same hole from two families */
            continue;
        at = ast_MakeBinary(OP_ADD, ast_Copy(ht[i]), ast_Copy(eps));
        v = value_at(f, var, at);
        ast_Cleanup(at);
        ok = v != NULL && approx_double(v, &a) && fabs(a) > 100;
        ast_Cleanup(v);
        at = ast_MakeBinary(OP_ADD, ast_Copy(ht[i + 1]), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(eps)));
        v = ok ? value_at(f, var, at) : NULL;
        ast_Cleanup(at);
        ok = ok && v != NULL && approx_double(v, &b) && fabs(b) > 100;
        ast_Cleanup(v);
        if(ok && a * b < 0) {
            all = true;
            continue;
        }
        for(j = 0, best = -1; ok && j < nr; j++)
            if(rx[j] > hx[i] && rx[j] < hx[i + 1] && (best < 0 || (a > 0 ? ry[j] < ry[best] : ry[j] > ry[best])))
                best = j;
        ok = ok && best >= 0;
        if(ok) {
            memset(&out[ns], 0, sizeof out[ns]);
            tmp = ast_Copy(rt[best]);
            simplify(tmp, SIMP_ALL);
            if(a > 0) {
                out[ns].lo = tmp;
                out[ns].lo_in = true;
                out[ns].ylo = (float)ry[best];
                out[ns].yhi = INFINITY;
            } else {
                out[ns].hi = tmp;
                out[ns].hi_in = true;
                out[ns].ylo = -INFINITY;
                out[ns].yhi = (float)ry[best];
            }
            ns++;
        }
    }
    ast_Cleanup(eps);
    for(i = 0; i < nh; i++)
        ast_Cleanup(ht[i]);
    for(i = 0; i < nr; i++)
        ast_Cleanup(rt[i]);
    for(i = 0; i < n && i < SOLVE_MAX; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(d);
    if(!ok || (!all && ns == 0)) {
        for(i = 0; i < ns; i++)
            span_free(&out[i]);
        return 0;
    }
    if(all) {
        for(i = 0; i < ns; i++)
            span_free(&out[i]);
        memset(&out[0], 0, sizeof out[0]); /*no ends, all reals*/
        return 1;
    }
    return ns;
}

/* everything range_run needs worked out, NULL when it went fine, a message when not */
static const char *work_out(pcas_ast_t *f, Symbol var, ans_t **out) {
    pcas_ast_t *xs[SOLVE_MAX] = { NULL }, *flat = NULL;
    cut_t cuts[CUTS_MAX], *ends[CUTS_MAX + 2];
    span_t spans[CUTS_MAX + 1];
    float xf[SOLVE_MAX], far = 10;
    const char *fail = NULL;
    domain_t d;
    asym_t a;
    int nc = 0, nx, ns = 0, ne = 0, i, j;
    bool have_a;

    if(!has_symbol(f, var)) { /* range(3), just y = 3 */
        spans[0].lo = ast_Copy(f);
        spans[0].hi = ast_Copy(f);
        if(!decimal(f, &spans[0].ylo)) {
            span_free(&spans[0]);
            return "not real";
        }
        spans[0].yhi = spans[0].ylo;
        spans[0].lo_in = spans[0].hi_in = true;
        *out = union_ans(spans, 1, false);
        return NULL;
    }
    if(wave_span(f, var, &spans[0])) { /*no turning points to list, they repeat for ever*/
        *out = union_ans(spans, 1, false);
        return NULL;
    }
    if(periodic_span(f, var, &spans[0])) {
        *out = union_ans(spans, 1, false);
        return NULL;
    }
    if(both_infinities(f, var)) {
        memset(&spans[0], 0, sizeof spans[0]); /*no ends, all reals*/
        *out = union_ans(spans, 1, false);
        return NULL;
    }
    if((nx = pole_spans(f, var, spans, 8)) > 0) { /* nx is free to use here, turning() comes after */
        *out = union_ans(spans, nx, false);
        return NULL;
    }
    if(pole_to_pole(f, var)) {
        memset(&spans[0], 0, sizeof spans[0]); /*no ends, all reals*/
        *out = union_ans(spans, 1, false);
        return NULL;
    }
    if(!domain(f, var, &d))
        return "no domain";
    if(d.empty) {
        domain_free(&d);
        return "no domain";
    }
    have_a = asym(f, var, &a);
    if(!have_a)
        memset(&a, 0, sizeof a);

    for(i = 0; i < d.nholes && fail == NULL; i++) {
        cuts[nc].at = d.holes[i];
        cuts[nc].kind = CUT_HOLE;
        if(!decimal(d.holes[i], &cuts[nc].x))
            fail = "periodic: unsupported";
        for(j = 0; j < a.nvert && fail == NULL; j++) {
            float v;

            if(decimal(a.vert[j], &v) && same_y(v, cuts[nc].x))
                cuts[nc].kind = CUT_VERT;
        }
        nc++;
    }
    qsort(cuts, (size_t)nc, sizeof *cuts, by_cut);

    nx = fail == NULL ? turning(f, var, xs) : 0;
    if(nx == SOLVE_UNKNOWN)
        fail = "turns: undecided";
    if(nx < 0)
        nx = 0;
    for(i = 0; i < nx && fail == NULL; i++)
        if(!decimal(xs[i], &xf[i]))
            fail = "periodic: unsupported";

    /* the ends of each piece, in order: the lower bound (or NULL), the holes, the upper bound */
    if(fail == NULL) {
        static cut_t lower, upper;

        if(d.lower != NULL) {
            lower.at = d.lower;
            lower.kind = d.lower_open ? CUT_OPEN : CUT_CLOSED;
            if(!decimal(d.lower, &lower.x))
                fail = "domain start: undecided";
        }
        if(d.upper != NULL) {
            upper.at = d.upper;
            upper.kind = d.upper_open ? CUT_OPEN : CUT_CLOSED;
            if(!decimal(d.upper, &upper.x))
                fail = "domain end: undecided";
        }
        ends[ne++] = d.lower != NULL ? &lower : NULL;
        for(i = 0; i < nc; i++)
            ends[ne++] = &cuts[i];
        ends[ne++] = d.upper != NULL ? &upper : NULL;
    }

    /* far enough out that nothing interesting is left past it */
    for(i = 0; i < nc; i++)
        far = fmaxf(far, 2 * fabsf(cuts[i].x) + 10);
    for(i = 0; i < nx; i++)
        far = fmaxf(far, 2 * fabsf(xf[i]) + 10);

    if(fail == NULL) {
        flat = ast_Copy(f);
        simplify(flat, SIMP_ALL);
        comdenom(flat, true);
    }
    for(i = 0; i + 1 < ne && fail == NULL; i++)
        if(piece_span(f, flat, var, &a, ends[i], ends[i + 1], xs, xf, nx, far, &spans[ns]))
            ns++;
        else
            fail = "no limit";

    if(fail == NULL)
        *out = union_ans(spans, ns, d.partial);
    else
        for(i = 0; i < ns; i++)
            span_free(&spans[i]);

    if(flat != NULL)
        ast_Cleanup(flat);
    for(i = 0; i < nx; i++)
        ast_Cleanup(xs[i]);
    if(have_a)
        asym_free(&a);
    domain_free(&d);
    if(fail != NULL && has_other_letter(f, var) && (strcmp(fail, "no limit") == 0 || strcmp(fail, "periodic: unsupported") == 0)) /*decimal() and the limits need numbers*/
        return "f: numbers besides x";
    return fail;
}

bool range_run(const char *cmd, char *src) {
    pcas_ast_t *f;
    Symbol var;
    char shown;
    const char *fail = NULL, *why;
    ans_t *out = NULL;
    clock_t start;

    if(cmd == NULL || strcmp(cmd, "range") != 0)
        return false;
    f = read_f(src, "range(f [,x])", &var, &shown, &why);
    if(f == NULL) {
        push_ans(NULL, why, 0);
        return true;
    }

    start = clock();
    simplify(f, SIMP_ALL);
    if(pcas_cancelled)
        fail = pcas_oom ? "no memory" : "break";
    else
        fail = work_out(f, var, &out);
    if(fail == NULL && pcas_cancelled) {
        ans_free(out);
        out = NULL;
        fail = pcas_oom ? "no memory" : "break";
    }
    push_ans(out, fail, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    ast_Cleanup(f);
    return true;
}

#endif
