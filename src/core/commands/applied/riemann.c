#ifndef FLX_NO_RIEMANN

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/args.h"
#include "core/values.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"

#include <math.h>

/* riemann( and its steps */

#define RIEMANN_MAX 50
#define RIEMANN_LIST 8 /* up to this many rectangles the page lists the points and the heights */

/* steps page: h = (b - a)/n, h worked out, the points and f at each when there are few, then h times the heights as they're added. side is -1, 0 or 1. false when nothing went on the page */
static bool riemann_note(steps_t *st, pcas_ast_t *f, Symbol var, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *count, pcas_ast_t **pts, pcas_ast_t **ys, int n, pcas_ast_t *heights, double side) {
    static const char *const where[] = { "x = a, a + h, a + 2h, ...", "x = a + h/2, a + 3h/2, ...", "x = a + h, a + 2h, ..., b" };
    pcas_ast_t *h = ast_MakeSymbol(SYM_H), *w, *x;
    step_t *l;
    bool ok = true;

    if(st->n > 0) {
        ast_Cleanup(h);
        return false;
    }
    w = ast_MakeBinary(OP_DIV, applied_typed_minus(ast_Copy(b), ast_Copy(a)), ast_Copy(count));
    l = steps_eq_typed(st, ast_Copy(h), ast_Copy(w));
    simplify(w, SIMP_ALL);
    steps_rule(l, "(b - a)/n");
    l = steps_eq(st, h, ast_Copy(w));
    if(n <= RIEMANN_LIST) {
        steps_rule(l, where[(int)side + 1]);
        x = ast_MakeSymbol((Symbol)var);
        ok = applied_point_lines(st, NULL, x, pts, NULL, 0, n);
        if(ok) {
            steps_rule(&st->line[st->n - 1], "y = f(x)");
            ok = applied_point_lines(st, f, x, pts, ys, 0, n);
        }
        ast_Cleanup(x);
        if(ok)
            steps_rule(&st->line[st->n - 1], "h(y1 + y2 + ...)");
    } else {
        steps_rule(l, side < 0 ? "f(a), f(a + h), ..." : side > 0 ? "f(a + h), ..., f(b)" : "f(a + h/2), ...");
    }
    l = ok ? steps_expr(st, ast_MakeBinary(OP_MULT, w, ast_Copy(heights))) : NULL;
    if(l == NULL) {
        if(!ok)
            ast_Cleanup(w); /* steps_expr frees it otherwise */
        steps_cut(st, 0);
        return false;
    }
    l->as_is = true;
    return true;
}

/* n rectanlges under f from a to b, heights from the left end (side -1), the middle (0) or the right end (1) of each. the sum worked out */
static ans_t *applied_riemann(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *count, pcas_ast_t *side, Symbol var, const char **message) {
    pcas_ast_t *width, *sum, *at, *k, *y, *pts[RIEMANN_LIST] = { NULL }, *ys[RIEMANN_LIST] = { NULL };
    double n, s, lo, hi;
    ans_t *out = NULL;
    bool noted;
    int i;

    if(!approx_double(count, &n) || n < 1 || n > RIEMANN_MAX || n != floor(n) || !approx_double(side, &s) || (s != -1 && s != 0 && s != 1)) {
        *message = "args: n 1-50 and side l m r";
        return NULL;
    }
    if(!approx_double(a, &lo) || !approx_double(b, &hi)) {
        *message = "ends: numbers";
        return NULL;
    }
    if(lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    width = ast_MakeBinary(OP_DIV, minus(ast_Copy(b), ast_Copy(a)), ast_Copy(count));
    sum = ast_MakeOperator(OP_ADD);
    for(i = 0; i < (int)n && !pcas_cancelled; i++) {
        /* a + (i + 0, 1/2 or 1) width */
        k = ast_MakeBinary(OP_DIV, ast_MakeInt(2 * i + (int)s + 1), ast_MakeInt(2));
        at = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_MULT, k, ast_Copy(width)));
        simplify(at, SIMP_ALL);
        y = value_at(f, var, at);
        if(i < RIEMANN_LIST) {
            pts[i] = at; /* the page lists these */
            ys[i] = y;
        } else {
            ast_Cleanup(at);
        }
        ast_ChildAppend(sum, y);
    }
    if(!pcas_cancelled) {
        noted = applied_rec != NULL && riemann_note(applied_rec, f, var, a, b, count, pts, ys, (int)n, sum, s);
        sum = ast_MakeBinary(OP_MULT, sum, width);
        width = NULL;
        simplify(sum, SIMP_ALL);
        if(noted) {
            steps_rule(&applied_rec->line[applied_rec->n - 1], "a + b + ...");
            if(steps_expr(applied_rec, ast_Copy(sum)) == NULL)
                steps_cut(applied_rec, 0);
        }
        out = labelled_ans("sum =", value_ans(sum));
    }
    for(i = 0; i < RIEMANN_LIST; i++)
        ast_Cleanup(pts[i]);
    ast_Cleanup(width);
    ast_Cleanup(sum);
    return out;
}

/* left, middle or right typed out (any case, the e and i come through as the constants) as -1, 0, 1. NULL if it isn't one */
static const char *applied_side_word(const char *s) {
    static const char *const words[] = { "left", "middle", "right" }, *const values[] = { "-1", "0", "1" };
    int i;
    size_t k;

    for(i = 0; i < 3; i++) {
        for(k = 0; words[i][k] != '\0' && (s[k] | 0x20) == words[i][k]; k++)
            ;
        if(words[i][k] == '\0' && s[k] == '\0')
            return values[i];
    }
    return NULL;
}

static ans_t *riemann_calc(applied_job_t *j) {
    return applied_riemann(j->a[0], j->a[1], j->a[2], j->a[3], j->a[4], j->var, j->message);
}

static int middle(char **piece, int n, Symbol *var) {
    const char *side;

    if(n >= 5 && (side = applied_side_word(piece[4])) != NULL)
        piece[4] = (char *)side;
    if(n == 4 || (n == 5 && args_var(piece[4], var, NULL))) {
        /* no side is the middle */
        piece[n] = piece[4];
        piece[4] = (char *)"0";
        n++;
    }
    return n;
}

const applied_cmd_t applied_riemann_cmd = { "riemann", "riemann(f, a<=x<=b, n [,side])", 5, 6, LETTER_FULL, false, true, NULL, middle, NULL, riemann_calc };

#endif
