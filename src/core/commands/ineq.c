#include "core/commands/ineq.h"

#include "core/core.h"
#include "core/values.h"
#include "core/numval.h"
#include "core/settings.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/cas/cas.h"
#include "editor/editor.h"

/*
    inequalities by a sign chart, the way you'd do it on paper. the edges are
    where the top is 0 and where the bottom is 0, sorted by their decimals.
    between two edges the sign can't change, so one test point says it for the
    whole gap. an edge counts itself when it's <= or >= and it's a root of the
    top, never when it's a hole
*/

#define EDGES_MAX (2 * SOLVE_MAX)
#define NUMERIC_EDGES 8 /* roots the numeric fallback keeps */

typedef struct {
    pcas_ast_t *at; /* exact, for the answer */
    float x; /* for sorting and picking test points */
    bool hole;
    bool bound; /* a closed end of the domain, in or out by f's own sign there */
} edge_t;

/* an edge at x, or the one already there with hole added. *root goes into the list (and becomes NULL) when it's new. the index, -1 when the list is full */
static int push_edge(edge_t *edges, int *n, pcas_ast_t **root, float x, bool hole) {
    int k;

    for(k = 0; k < *n && fabsf(edges[k].x - x) > 1e-6F * (1 + fabsf(x)); k++)
        ;
    if(k < *n) {
        edges[k].hole |= hole; /* x/x, top and bottom both 0, still a hole */
        return k;
    }
    if(*n == EDGES_MAX)
        return -1;
    edges[*n].at = *root;
    edges[*n].x = x;
    edges[*n].hole = hole;
    edges[*n].bound = false;
    *root = NULL;
    return (*n)++;
}

/* the real roots of e = 0 as edges, a root already there just gets hole added.
   false when solve gives up or a root isn't a plain number (a trig family with
   its n, another letter) */
static bool add_roots(pcas_ast_t *e, Symbol var, bool hole, edge_t *edges, int *n) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL };
    bool ok = true;
    int got, i, k;

    got = solve(e, var, roots);
    if(got == SOLVE_UNKNOWN || got == SOLVE_ALL)
        return false; /* SOLVE_ALL can't happen, the caller takes out the no-x case first */

    for(i = 0; i < got && ok; i++) {
        pcas_ast_t *d = ast_Copy(roots[i]);
        float x = 0;

        approx(d);
        ok = num_float(d, &x) && isfinite(x);
        ast_Cleanup(d);
        if(!ok)
            break;
        k = push_edge(edges, n, &roots[i], x, hole);
        ok = k >= 0;
    }

    for(i = 0; i < got; i++)
        if(roots[i] != NULL)
            ast_Cleanup(roots[i]);
    return ok;
}

static int restrictions(pcas_ast_t *e, Symbol var, pcas_ast_t **u, char *rel);
static int by_x(const void *a, const void *b);
static int sign_at(pcas_ast_t *f, Symbol var, float x);
static bool wanted(int sign, char rel);

/* domain ends and holes as edges, a closed end in or out by f's own sign. one ln / root: the roots of its inside are edges too, and *undef says a gap f isn't a number in is outside (ln(x^2) at 0) */
static void domain_edges(pcas_ast_t *f, Symbol var, edge_t *edges, int *n, bool *has_lo, float *lof, bool *has_hi, float *hif, bool *undef) {
    domain_t d;
    pcas_ast_t *p, *u = NULL;
    char rel = '>';
    float x;
    int i, k;

    if(!domain(f, var, &d)) {
        domain_free(&d);
        return;
    }
    if(d.partial && d.lower == NULL && d.upper == NULL && !d.empty && restrictions(f, var, &u, &rel) == 1) {
        if(add_roots(u, var, rel != CH_GE, edges, n)) {
            for(i = 0; i < *n && rel == CH_GE; i++) /* sqrt(u) is fine where u is 0, f's own sign says if it counts */
                if(fabsf(num_at(u, var, edges[i].x)) < 1e-4F * (1 + fabsf(edges[i].x)))
                    edges[i].bound = true;
            *undef = true;
        }
    }
    for(i = 0; !d.empty && i < 2 + d.nholes && !pcas_cancelled; i++) {
        p = i == 0 ? d.lower : i == 1 ? d.upper : d.holes[i - 2];
        if(p == NULL || has_symbol(p, SYM_N))
            continue;
        p = ast_Copy(p);
        approx(p);
        if(!num_float(p, &x) || !isfinite(x)) {
            ast_Cleanup(p);
            continue;
        }
        ast_Cleanup(p);
        p = ast_Copy(i == 0 ? d.lower : i == 1 ? d.upper : d.holes[i - 2]);
        k = push_edge(edges, n, &p, x, i >= 2 || (i == 0 ? d.lower_open : d.upper_open));
        ast_Cleanup(p); /* NULL when it went in */
        if(k >= 0 && i < 2 && !(i == 0 ? d.lower_open : d.upper_open))
            edges[k].bound = true;
        if(i == 0) {
            *has_lo = true;
            *lof = x;
        } else if(i == 1) {
            *has_hi = true;
            *hif = x;
        }
    }
    domain_free(&d);
}

/* a root family (2Npi + pi/6) as a number, N at n */
static bool family_at(pcas_ast_t *r, int n, float *x) {
    pcas_ast_t *e = ast_Copy(r), *nv = ast_MakeSymbol(SYM_N), *at = ast_MakeInt(n);
    bool ok;

    if(e == NULL || nv == NULL || at == NULL) {
        ast_Cleanup(e);
        ast_Cleanup(nv);
        ast_Cleanup(at);
        return false;
    }
    substitute(e, nv, at);
    approx(e);
    ok = num_float(e, x) && isfinite(*x);
    ast_Cleanup(e);
    ast_Cleanup(nv);
    ast_Cleanup(at);
    return ok;
}

/* the family r with N put in as m N + s, tidied */
static pcas_ast_t *family_shift(pcas_ast_t *r, int m, int s) {
    pcas_ast_t *e = ast_Copy(r), *nv = ast_MakeSymbol(SYM_N);
    pcas_ast_t *with = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(m), ast_MakeSymbol(SYM_N)), ast_MakeInt(s));

    substitute(e, nv, with);
    ast_Cleanup(nv);
    ast_Cleanup(with);
    simplify(e, SIMP_ALL);
    return e;
}

/* what N adds to a root family, 2pi for 2Npi + pi/6, as a tree */
static pcas_ast_t *family_step(pcas_ast_t *r) {
    pcas_ast_t *one = ast_Copy(r), *zero = ast_Copy(r), *nv = ast_MakeSymbol(SYM_N), *a = ast_MakeInt(1), *b = ast_MakeInt(0), *step;

    substitute(one, nv, a);
    substitute(zero, nv, b);
    ast_Cleanup(nv);
    ast_Cleanup(a);
    ast_Cleanup(b);
    step = ast_MakeBinary(OP_ADD, one, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), zero));
    simplify(step, SIMP_ALL);
    return step;
}

/* sin(x) > 1/2 and friends: every root is a family with an N, f repeats every P. the roots of one period charted like the rest, the answer is a piece for each run with 2Npi in its ends. NULL when it isn't that */
static ans_t *periodic_ans(pcas_ast_t *top, pcas_ast_t *bottom, pcas_ast_t *g, Symbol var, char shown, char rel, bool one_row) {
    pcas_ast_t *roots[2 * SOLVE_MAX] = { NULL }, *period = NULL, *piece[EDGES_MAX + 1], *lists[2];
    edge_t edges[EDGES_MAX];
    domain_t dm;
    float v0[2 * SOLVE_MAX], d[2 * SOLVE_MAX], big = 0, v1 = 0, t, x;
    bool truthv[2 * EDGES_MAX], hole[2 * SOLVE_MAX], ok = true, any = false, all = true;
    ans_t *col = NULL;
    int nr = 0, got, i, j, m, s, n = 0, f0 = -1, u, pieces = 0, runs = 0;

    lists[0] = top;
    lists[1] = bottom;
    for(j = 0; j < 2 && ok; j++) {
        if(lists[j] == NULL || !has_symbol(lists[j], var))
            continue;
        got = solve(lists[j], var, roots + nr);
        if(got < 0 || nr + got > 2 * SOLVE_MAX) {
            ok = false;
            break;
        }
        for(i = 0; i < got; i++)
            hole[nr + i] = j == 1;
        nr += got;
    }
    if(ok && domain(g, var, &dm)) { /* the poles of tan(x) */
        for(i = 0; i < dm.nholes && nr < 2 * SOLVE_MAX; i++) {
            if(!has_symbol(dm.holes[i], SYM_N))
                continue;
            roots[nr] = ast_Copy(dm.holes[i]);
            hole[nr++] = true;
        }
        domain_free(&dm);
    }
    for(i = 0; i < nr && ok; i++) {
        ok = has_symbol(roots[i], SYM_N) && family_at(roots[i], 0, &v0[i]) && family_at(roots[i], 1, &v1);
        d[i] = v1 - v0[i];
        ok = ok && fabsf(d[i]) > 1e-5F;
        if(ok && fabsf(d[i]) > big) { /* the longest one is the period */
            big = fabsf(d[i]);
            ast_Cleanup(period);
            period = family_step(roots[i]);
            if(d[i] < 0)
                period = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), period);
            simplify(period, SIMP_ALL);
        }
    }
    for(m = 1; ok && m <= 4; m++) { /* first multiple of the root spacing where the sign repeats (e^x sin(x) only its sign does), samples on both sides of 0 cuz x sin(x) repeats on one side only */
        for(i = 0, s = 0; i < 8 && s == 0; i++) {
            t = -3.3F + 0.91F * (float)i;
            x = num_at(g, var, t);
            v1 = num_at(g, var, t + (float)m * big);
            if(!isnan(x) && !isnan(v1) && fabsf(x) > 1e-4F && fabsf(v1) > 1e-4F && (x > 0) != (v1 > 0))
                s = 1;
        }
        if(s == 0)
            break;
    }
    ok = ok && m <= 4;
    if(ok && m > 1) {
        big *= (float)m;
        period = ast_MakeBinary(OP_MULT, ast_MakeInt(m), period);
        simplify(period, SIMP_ALL);
    }
    for(i = 0; i < nr && ok; i++) { /* a family that goes round in P / m has m of them in a period */
        m = (int)floorf(big / fabsf(d[i]) + 0.5F);
        ok = m >= 1 && fabsf(m * fabsf(d[i]) - big) < 1e-3F * big;
        for(s = -20; ok && s <= 20; s++) {
            x = v0[i] + (float)s * d[i];
            if(x >= -1e-4F * big && x < big - 1e-4F * big) {
                pcas_ast_t *e = family_shift(roots[i], m, s);

                ok = push_edge(edges, &n, &e, x, hole[i]) >= 0;
                ast_Cleanup(e);
            }
        }
    }
    if(ok && n > 0) {
        qsort(edges, (size_t)n, sizeof *edges, by_x);
        for(i = 0; i < n && ok; i++) {
            t = i + 1 < n ? (edges[i].x + edges[i + 1].x) / 2 : (edges[i].x + edges[0].x + big) / 2;
            truthv[2 * i] = (rel == CH_LE || rel == CH_GE) && !edges[i].hole;
            s = sign_at(g, var, t);
            ok = s != 2;
            truthv[2 * i + 1] = ok && wanted(s, rel);
        }
        for(i = 0; i < 2 * n; i++) {
            any |= truthv[i];
            all &= truthv[i];
            if(!truthv[i] && f0 < 0)
                f0 = i;
        }
    }
    if(ok && n > 0) {
        if(all) {
            col = ans_text("true", 0);
        } else if(!any) {
            col = ans_text("false", 0);
        } else {
            col = one_row ? ans_row(0) : ans_col(0);
            for(u = f0 + 1; u <= f0 + 2 * n; u++) {
                int a, b, lo_abs, hi_abs, w;
                pcas_ast_t *hi;

                if(!truthv[u % (2 * n)])
                    continue;
                a = u;
                while(u + 1 <= f0 + 2 * n && truthv[(u + 1) % (2 * n)])
                    u++;
                b = u;
                lo_abs = a % 2 == 0 ? a / 2 : (a - 1) / 2;
                hi_abs = b % 2 == 0 ? b / 2 : (b + 1) / 2;
                w = hi_abs / n - lo_abs / n;
                hi = edges[hi_abs % n].at;
                if(w > 0) { /* the run goes round past the end of the period */
                    hi = ast_MakeBinary(OP_ADD, ast_Copy(hi), ast_MakeBinary(OP_MULT, ast_MakeInt(w), ast_Copy(period)));
                    simplify(hi, SIMP_ALL);
                    piece[pieces++] = hi;
                }
                if(runs++ > 0) {
                    if(one_row) {
                        ans_add(col, ans_space(1));
                        ans_add(col, ans_text("or", 0));
                        ans_add(col, ans_space(1));
                    } else {
                        ans_add(col, ans_text("or", 0));
                    }
                }
                ans_add(col, ineq_row(shown, edges[lo_abs % n].at, a % 2 == 0, hi, b % 2 == 0));
            }
        }
    } else if(ok) { /* no roots in a period, the sign is the same everywhere */
        s = sign_at(g, var, 0.3F);
        if(s != 2)
            col = ans_text(wanted(s, rel) ? "true" : "false", 0);
    }
    for(i = 0; i < pieces; i++)
        ast_Cleanup(piece[i]);
    for(i = 0; i < n; i++)
        ast_Cleanup(edges[i].at);
    for(i = 0; i < nr; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(period);
    return col;
}

static int by_x(const void *a, const void *b) {
    float x = ((const edge_t *)a)->x, y = ((const edge_t *)b)->x;

    return x < y ? -1 : x > y;
}

/* the sign of f at x, -1 0 or 1, 2 when it can't tell (an i, another letter) */
static int sign_at(pcas_ast_t *f, Symbol var, float x) {
    float y = num_at(f, var, x);

    if(isnan(y))
        return 2;
    return y > 0 ? 1 : y < 0 ? -1 : 0;
}

/* where to test the gap before edge i (i = n is the one after the last edge).
   the two ends go out by at least 1 */
static float test_point(const edge_t *edges, int n, int i) {
    if(n == 0)
        return 0;
    if(i == 0)
        return edges[0].x - (fabsf(edges[0].x) > 1 ? fabsf(edges[0].x) : 1);
    if(i == n)
        return edges[n - 1].x + (fabsf(edges[n - 1].x) > 1 ? fabsf(edges[n - 1].x) : 1);
    return (edges[i - 1].x + edges[i].x) / 2;
}

static bool wanted(int sign, char rel) {
    return rel == '<' || rel == CH_LE ? sign < 0 : sign > 0;
}

static void put_text(ans_t *row, const char *t) {
    ans_add(row, ans_space(1));
    ans_add(row, ans_text(t, 0));
    ans_add(row, ans_space(1));
}

/* value_ans tidies the tree it gets, an edge can show up in two pieces */
static void put_value(ans_t *row, pcas_ast_t *v) {
    pcas_ast_t *c = ast_Copy(v);

    ans_add(row, value_ans(c));
    ast_Cleanup(c);
}

/* one piece: lo < x < hi, x <= hi, x > lo or x = c. NULL for no end on a side */
ans_t *ineq_row(char shown, pcas_ast_t *lo, bool lo_in, pcas_ast_t *hi, bool hi_in) {
    char name[2] = { shown, '\0' }, lt[2] = { '<', '\0' }, le[2] = { CH_LE, '\0' };
    ans_t *row = ans_row(0);

    if(lo != NULL && lo == hi) {
        ans_add(row, ans_text(name, 0));
        put_text(row, "=");
        put_value(row, lo);
    } else if(hi == NULL) {
        char gt[2] = { '>', '\0' }, ge[2] = { CH_GE, '\0' };

        ans_add(row, ans_text(name, 0));
        put_text(row, lo_in ? ge : gt);
        put_value(row, lo);
    } else {
        if(lo != NULL) {
            put_value(row, lo);
            put_text(row, lo_in ? le : lt);
        }
        ans_add(row, ans_text(name, 0));
        put_text(row, hi_in ? le : lt);
        put_value(row, hi);
    }
    return row;
}

/* the chart as one list: gap 0, edge 0, gap 1, ..., gap n. even p is a gap */
static bool truth(const bool *gap, const bool *edge, int p) {
    return p % 2 == 0 ? gap[p / 2] : edge[p / 2];
}

/* e^x, 2^x, pi factors out of a product, top and bottom, they never change the sign. one factor always stays */
static void strip_positive(pcas_ast_t *e) {
    pcas_ast_t *c, *next, *gone;
    int keep = 0;

    if(isoptype(e, OP_DIV)) {
        strip_positive(ast_ChildGet(e, 0));
        strip_positive(ast_ChildGet(e, 1));
        return;
    }
    if(!isoptype(e, OP_MULT))
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        keep += !known_positive(c);
    if(keep == 0)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = next) {
        next = c->next;
        if(known_positive(c) && (gone = ast_ChildRemove(e, c)) != NULL)
            ast_Cleanup(gone);
    }
    if(ast_ChildLength(e) == 1)
        replace_node(e, ast_ChildGet(e, 0));
}

/* a fraction with the letter on the bottom, a negative power of it, tan and friends: the sign can flip across a pole with no root there */
static bool pole_risk(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c;
    double v;

    if(e->type != NODE_OPERATOR || !has_symbol(e, var))
        return false;
    if((isoptype(e, OP_DIV) && has_symbol(ast_ChildGet(e, 1), var)) || isoptype(e, OP_TAN) || isoptype(e, OP_COT) || isoptype(e, OP_SEC) || isoptype(e, OP_CSC))
        return true;
    if(isoptype(e, OP_POW) && has_symbol(ast_ChildGet(e, 0), var) && (!approx_double(ast_ChildGet(e, 1), &v) || v < 0))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(pole_risk(c, var))
            return true;
    return false;
}

/* the sign chart on the numeric roots of f when the exact ones can't be found, ln(x) > x - 2. rows of text with decimals, NULL when there's nothing numeric to say */
static ans_t *numeric_ineq(pcas_ast_t *f, Symbol var, char shown, char rel) {
    double r[NUMERIC_EDGES], t, v;
    bool gap[NUMERIC_EDGES + 1], edge[NUMERIC_EDGES];
    pcas_ast_t *x = ast_MakeSymbol(var);
    ans_t *col = NULL;
    int n = 0, i, j, p, q, runs = 0;

    if(x == NULL || pcas_cancelled || pole_risk(f, var) || (n = solve_numeric(f, var, r, NUMERIC_EDGES)) < 0 || n >= NUMERIC_EDGES) { /* full is probably more past it */
        ast_Cleanup(x);
        return NULL;
    }
    for(i = 1; i < n; i++) /* in order, the chart reads left to right */
        for(j = i; j > 0 && r[j - 1] > r[j]; j--) {
            t = r[j];
            r[j] = r[j - 1];
            r[j - 1] = t;
        }
    for(i = 0; i <= n; i++) { /* a few points in each gap, a half defined gap (ln(x) left of 0) isn't something to guess at */
        static const double at[3] = { 0.05, 0.5, 0.95 }, out[3] = { 0.001, 1, 10 };
        int seen = 0, pos = 0, k;

        for(k = 0; k < 3; k++) {
            t = i > 0 && i < n ? r[i - 1] + (r[i] - r[i - 1]) * at[k]
              : i == 0 && n > 0 ? r[0] - out[k]
              : n > 0 ? r[n - 1] + out[k]
              : (k - 1) * 10.0;
            if(number_at(f, x, t, &v)) {
                seen++;
                pos += v > 0 ? 1 : v < 0 ? -1 : 0;
            }
        }
        if(seen != 0 && seen != 3) /* mixed */
            break;
        if(seen == 3 && pos != 3 && pos != -3)
            break;
        gap[i] = seen == 3 && wanted(pos > 0 ? 1 : -1, rel);
    }
    if(i <= n) { /* broke out */
        ast_Cleanup(x);
        return NULL;
    }
    for(i = 0; i < n; i++)
        edge[i] = rel == CH_LE || rel == CH_GE;
    col = ans_col(0);
    for(p = 0; p <= 2 * n; p++) {
        char text[96], a[24], b[24];
        int len;

        if(!truth(gap, edge, p))
            continue;
        for(q = p; q + 1 <= 2 * n && truth(gap, edge, q + 1); q++)
            ;
        if(p == 0 && q == 2 * n) {
            ans_free(col);
            col = ans_text("true", 0);
            runs = 1;
            break;
        }
        if(p > 0)
            num_text(r[p % 2 == 0 ? p / 2 - 1 : p / 2], 6, a);
        if(q < 2 * n)
            num_text(r[q / 2], 6, b);
        len = 0;
        if(p > 0 && q < 2 * n) {
            strcpy(text, a);
            len = (int)strlen(text);
            text[len++] = p % 2 == 1 ? CH_LE : '<';
            text[len++] = shown;
            text[len++] = q % 2 == 1 ? CH_LE : '<';
            strcpy(text + len, b);
        } else if(p > 0) {
            text[len++] = shown;
            text[len++] = p % 2 == 1 ? CH_GE : '>';
            strcpy(text + len, a);
        } else {
            text[len++] = shown;
            text[len++] = q % 2 == 1 ? CH_LE : '<';
            strcpy(text + len, b);
        }
        if(runs++ > 0)
            ans_add(col, ans_text("or", 0));
        ans_add(col, ans_text(text, 0));
        p = q;
    }
    if(runs == 0) {
        ans_free(col);
        col = ans_text("false", 0);
    } else if(col != NULL) {
        ans_add(col, ans_text("(numeric)", 0));
    }
    ast_Cleanup(x);
    return col;
}

/* x > a, 2x + a <= b: one end, from the root of a line whose lead is a number. letters in it give the answer no number to test at */
static ans_t *line_letters_ans(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var, char shown, char rel, bool one_row) {
    pcas_ast_t *lead = NULL, *root[SOLVE_MAX] = { NULL }, *copy = ast_Copy(top);
    ans_t *col = NULL;
    bool up, closed = rel == CH_LE || rel == CH_GE;
    int i;

    /* a letter in the bottom has no sign either, x/a > 1 flips with a */
    if(copy == NULL || (bottom != NULL && (has_symbol(bottom, var) || has_other_letter(bottom, var))) || poly_degree(copy, var, &lead) != 1 || lead == NULL
       || lead->type != NODE_NUMBER || mp_rat_compare_zero(lead->op.num) == 0 || solve_ex(copy, var, root, false) != 1 || root[0] == NULL) {
        ast_Cleanup(copy);
        ast_Cleanup(lead);
        for(i = 0; i < SOLVE_MAX; i++)
            ast_Cleanup(root[i]);
        return NULL;
    }
    up = (rel == '>' || rel == CH_GE) == (mp_rat_compare_zero(lead->op.num) > 0); /*a negative lead turns it round*/
    col = one_row ? ans_row(0) : ans_col(0);
    ans_add(col, up ? ineq_row(shown, root[0], closed, NULL, false) : ineq_row(shown, NULL, false, root[0], closed));
    ast_Cleanup(copy);
    ast_Cleanup(lead);
    ast_Cleanup(root[0]);
    return col;
}

ans_t *ineq_ans(pcas_ast_t *f, Symbol var, char shown, char rel, bool one_row, const char **failure) {
    edge_t edges[EDGES_MAX];
    bool gap[EDGES_MAX + 1], edge[EDGES_MAX];
    pcas_ast_t *g = ast_Copy(f), *top, *bottom = NULL;
    const char *fail = NULL;
    ans_t *col = NULL;
    int n = 0, i, p, runs = 0;

    if(g == NULL) {
        *failure = "no memory";
        return NULL;
    }
    simplify(g, SIMP_ALL);
    comdenom(g, true);
    strip_positive(g);
    top = g;
    if(isoptype(g, OP_DIV)) {
        top = ast_ChildGet(g, 0);
        bottom = ast_ChildGet(g, 1);
    }

    if(!has_symbol(g, var)) {
        /* 3 < 5 and friends, or x - x < 1. just the one sign */
        int s = sign_at(g, var, 0);

        if(s == 2)
            fail = "sign: undecided";
        else
            col = ans_text(wanted(s, rel) || (s == 0 && (rel == CH_LE || rel == CH_GE)) ? "true" : "false", 0);
    } else if(!add_roots(top, var, false, edges, &n)
              || (bottom != NULL && has_symbol(bottom, var) && !add_roots(bottom, var, true, edges, &n))) {
        for(i = 0; i < n; i++)
            ast_Cleanup(edges[i].at);
        n = 0;
        if(has_other_letter(g, var)) /* a letter has no sign to test at */
            col = line_letters_ans(top, bottom, var, shown, rel, one_row);
        if(col == NULL && !has_other_letter(g, var))
            col = periodic_ans(top, bottom, g, var, shown, rel, one_row); /* sin(x) > 1/2 has roots with an N in them */
        if(col == NULL && !one_row && setting_angle != ANGLE_DEGREES && !has_other_letter(g, var))
            col = numeric_ineq(f, var, shown, rel); /* last resort, labelled */
        if(col == NULL)
            fail = has_other_letter(g, var) ? "can't solve with letters in it" : "no solution";
    } else {
        float lof = 0, hif = 0;
        bool has_lo = false, has_hi = false, undef = false;

        domain_edges(g, var, edges, &n, &has_lo, &lof, &has_hi, &hif, &undef);
        qsort(edges, (size_t)n, sizeof *edges, by_x);
        for(i = 0; i <= n && fail == NULL; i++) {
            float t = test_point(edges, n, i);
            int s = sign_at(g, var, t);

            if(s == 2 && (undef || (has_lo && t < lof) || (has_hi && t > hif))) { /* ln(x) < 1 left of 0 isn't a number, and isn't an answer */
                gap[i] = false;
                continue;
            }
            if(s == 2)
                fail = "sign: undecided";
            gap[i] = wanted(s, rel);
        }
        for(i = 0; i < n; i++) {
            if(edges[i].bound) { /* sqrt(x) >= 0 at 0 is in, sqrt(x) > 0 isn't */
                int s = sign_at(g, var, edges[i].x);

                edge[i] = s != 2 && (wanted(s, rel) || (s == 0 && (rel == CH_LE || rel == CH_GE)));
            } else {
                edge[i] = (rel == CH_LE || rel == CH_GE) && !edges[i].hole;
            }
        }
    }

    /* each run of true bits in a row is one piece of the answer. a run starting
       or ending on a gap has that side open, on an edge closed */
    if(fail == NULL && col == NULL) {
        col = one_row ? ans_row(0) : ans_col(0);
        for(p = 0; p <= 2 * n; p++) {
            pcas_ast_t *lo = NULL, *hi = NULL;
            int q = p;

            if(!truth(gap, edge, p))
                continue;
            while(q + 1 <= 2 * n && truth(gap, edge, q + 1))
                q++;
            if(p > 0)
                lo = edges[p % 2 == 0 ? p / 2 - 1 : p / 2].at;
            if(q < 2 * n)
                hi = edges[q / 2].at; /* the edge after gap q/2, or edge q/2 itself */

            if(lo == NULL && hi == NULL) {
                ans_free(col);
                col = ans_text("true", 0);
                runs = 1;
                break;
            }
            if(runs++ > 0) {
                if(one_row)
                    put_text(col, "or");
                else
                    ans_add(col, ans_text("or", 0));
            }
            ans_add(col, ineq_row(shown, lo, p % 2 == 1, hi, q % 2 == 1));
            p = q;
        }
        if(runs == 0) {
            ans_free(col);
            col = ans_text("false", 0);
        }
    }

    *failure = fail;

    for(i = 0; i < n; i++)
        ast_Cleanup(edges[i].at);
    ast_Cleanup(g);
    return col;
}

/* how many sqrt, ln and even roots of something with var in f, the last one's inside in *u and its sign in *rel */
static int restrictions(pcas_ast_t *e, Symbol var, pcas_ast_t **u, char *rel) {
    pcas_ast_t *c, *a, *b;
    double v;
    int n = 0;

    if(e->type != NODE_OPERATOR || !has_symbol(e, var))
        return 0;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        n += restrictions(c, var, u, rel);
    a = ast_ChildGet(e, 0);
    b = ast_ChildGet(e, 1);
    if(isoptype(e, OP_POW) && b != NULL && b->type == NODE_NUMBER && has_symbol(a, var) && approx_double(b, &v)
       && fabs(2 * v - floor(2 * v + 0.5)) < 1e-9 && fabs(v - floor(v + 0.5)) > 0.25) { /* x^(1/2), x^(-3/2) */
        *u = a;
        *rel = v < 0 ? '>' : CH_GE;
        n++;
    } else if(isoptype(e, OP_ROOT) && b != NULL && has_symbol(b, var) && !has_symbol(a, var) && approx_double(a, &v) && fmod(v, 2) == 0) {
        *u = b;
        *rel = CH_GE;
        n++;
    } else if(isoptype(e, OP_LOG) && b != NULL && has_symbol(b, var) && !has_symbol(a, var)) {
        *u = b;
        *rel = '>';
        n++;
    }
    return n;
}

ans_t *ineq_domain_ans(pcas_ast_t *f, Symbol var, char shown, const char **failure) {
    pcas_ast_t *u = NULL;
    char rel = '>';

    *failure = NULL;
    if(restrictions(f, var, &u, &rel) != 1)
        return NULL;
    return ineq_ans(u, var, shown, rel, true, failure);
}

void ineq_run(pcas_ast_t *f, Symbol var, char shown, char rel) {
    clock_t start = clock();
    const char *fail = NULL;
    ans_t *col = ineq_ans(f, var, shown, rel, false, &fail);

    push_ans(col, fail, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
}
