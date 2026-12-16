#if !defined(FLX_NO_EXTREMA) || !defined(FLX_NO_INFLECT)

#include "core/commands/calc1/calc1_cmds.h"
#include "core/commands/calc1.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/commands/ineq.h"
#include "core/work.h"
#include "engine/cas/steps.h"

#include <math.h>
#include <string.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

/* the sign of f a thousanth to one side of r (side is -1 or 1), 0 if it's 0, 2 if it isn't a number (a root with an n in it) */
static int sign_beside(pcas_ast_t *f, Symbol var, pcas_ast_t *r, int side) {
    pcas_ast_t *p = beside(r, side);
    pcas_ast_t *e = value_at(f, var, p);
    double v;
    int s = 2;

    if(approx_double(e, &v))
        s = v > 0 ? 1 : v < 0 ? -1 : 0;
    ast_Cleanup(e);
    ast_Cleanup(p);
    return s;
}

/* 1 max, -1 min, 2 inflection, 0 neither or can't tell: sign of d a thousandth either side of r (a number) */
static int turn_kind(pcas_ast_t *d, Symbol var, pcas_ast_t *r, bool inflection) {
    int before = sign_beside(d, var, r, -1), after = sign_beside(d, var, r, 1);

    if(before == 2 || after == 2 || before == 0 || after == 0 || before == after)
        return 0;
    return inflection ? 2 : before > 0 ? 1 : -1;
}

/* f at a member of a family. a periodic f is the same at N = 0 and N = 1 and that number is the answer, else it keeps the N (e^(-x) sin(x) gets smaller every turn) */
static pcas_ast_t *family_y(pcas_ast_t *f, Symbol var, pcas_ast_t *member) {
    pcas_ast_t *zero = ast_MakeInt(0), *one = ast_MakeInt(1), *m0 = value_at(member, SYM_N, zero), *m1 = value_at(member, SYM_N, one), *y0, *y1;
    double a, b;

    ast_Cleanup(zero);
    ast_Cleanup(one);
    y0 = value_at(f, var, m0);
    y1 = value_at(f, var, m1);
    ast_Cleanup(m0);
    ast_Cleanup(m1);
    if(y0 != NULL && y1 != NULL && approx_double(y0, &a) && approx_double(y1, &b) && fabs(a - b) <= 1e-6 * (1 + fabs(a))) {
        ast_Cleanup(y1);
        return y0;
    }
    ast_Cleanup(y0);
    ast_Cleanup(y1);
    return value_at(f, var, member);
}

/* r has an N in it (pi/4 + N pi): it's an even and an odd member, r at 2N and 2N + 1, each with its own kind of turn and y. one line when both come out the same, sin(x) at 2N pi and (2N + 1) pi is always an inflection at 0. lines added */
static int family_turns(pcas_ast_t *f, pcas_ast_t *d, Symbol var, pcas_ast_t *r, bool inflection, ans_t *col) {
    pcas_ast_t *member[2], *y[2], *nv, *with, *zero, *rep;
    int kind[2], k, lines = 0;

    for(k = 0; k < 2; k++) {
        nv = ast_MakeSymbol(SYM_N);
        with = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_N)), ast_MakeInt(k));
        member[k] = ast_Copy(r);
        substitute(member[k], nv, with);
        ast_Cleanup(nv);
        ast_Cleanup(with);
        simplify(member[k], SIMP_ALL);
        zero = ast_MakeInt(0);
        rep = value_at(member[k], SYM_N, zero); /* a number to look beside */
        ast_Cleanup(zero);
        kind[k] = turn_kind(d, var, rep, inflection);
        y[k] = kind[k] != 0 ? family_y(f, var, member[k]) : NULL;
        ast_Cleanup(rep);
    }
    if(kind[0] != 0 && kind[0] == kind[1] && ast_Compare(y[0], y[1])) { /* same kind and y, one line as it came */
        ans_add(col, labelled_ans(kind[0] == 2 ? "inflection" : kind[0] > 0 ? "max" : "min", point_ans(r, y[0])));
        lines = 1;
    } else {
        for(k = 0; k < 2; k++) {
            if(kind[k] == 0)
                continue;
            ans_add(col, labelled_ans(kind[k] == 2 ? "inflection" : kind[k] > 0 ? "max" : "min", point_ans(member[k], y[k])));
            lines++;
        }
    }
    for(k = 0; k < 2; k++) {
        ast_Cleanup(member[k]);
        ast_Cleanup(y[k]);
    }
    return lines;
}

ans_t *calc1_turning_points(pcas_ast_t *f, Symbol var, bool inflection, const char **message) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL }, *d = derive(f, var, inflection ? 2 : 1), *y;
    ans_t *col = NULL;
    int n, i, before, after, lines = 0, unsure = 0;

    if(d == NULL)
        return NULL;
    n = calc1_zeros_of(d, var, roots, message);
    if(n >= 0 && !pcas_cancelled)
        n = calc1_add_holes(f, d, var, roots, n); /* |x| turns at 0 where f' isn't 0 */
    if(n > 0) {
        col = ans_col(0);
        for(i = 0; i < n && !pcas_cancelled; i++) {
            if(has_symbol(roots[i], SYM_N)) {
                lines += family_turns(f, d, var, roots[i], inflection, col);
                continue;
            }
            before = sign_beside(d, var, roots[i], -1);
            after = sign_beside(d, var, roots[i], 1);
            if(before == 2 || after == 2) {
                unsure++;
                continue;
            }
            if(before == 0 || after == 0 || before == after)
                continue;
            y = value_at(f, var, roots[i]);
            ans_add(col, labelled_ans(inflection ? "inflection" : before > 0 ? "max" : "min", point_ans(roots[i], y)));
            ast_Cleanup(y);
            lines++;
        }
        if(lines == 0) {
            ans_free(col);
            col = NULL;
            *message = unsure > 0 ? "turns: undecided" : inflection ? "no inflection points" : "no max or min";
        }
    } else if(n == 0) {
        *message = inflection ? "no inflection points" : "no max or min";
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(d);
    return col;
}

#ifndef FLX_NO_EXTREMA
static ans_t *extrema_calc(calc1_job_t *j) {
    return calc1_turning_points(j->a[0], j->var, false, j->message);
}

const calc1_cmd_t calc1_extrema_cmd = { "extrema", "extrema(f [,x])", 1, 2, 1, STEPS_EXTREMA, extrema_calc, NULL, NULL, NULL };
#endif

#endif
