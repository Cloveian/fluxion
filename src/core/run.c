#include "core/run.h"
#include "engine/flx_features.h"
#include "core/core.h"
#include "core/host.h"
#include "core/history.h"
#include "core/args.h"
#include "core/paste.h"
#include "core/form.h"
#include "core/names.h"
#include "core/vars.h"
#include "core/values.h"
#include "core/numval.h"
#include "core/usage.h"
#include "core/settings.h"
#include "core/work.h"
#include "core/commands/commands.h"
#include "core/commands/polyfn.h"
#include "core/commands/calc1.h"
#include "core/commands/applied.h"
#include "core/commands/series.h"
#include "core/commands/given.h"
#include "core/commands/ineq.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/dbg.h"
#include "engine/parser.h"
#include "engine/cas/cas.h"
#include "engine/cas/identities.h"
#include "engine/cas/steps.h"
#include "editor/editor.h"
#include "render/chars.h"
#include "core/catalog.h"

/* running the engine */

#define NUMERIC_MAX 8 /* roots the numeric fallback keeps */

/* "x = 1.1673, 2.5 (numeric)" */
static ans_t *numeric_ans(char var, const double *r, int n) {
    char text[NUMERIC_MAX * 18 + 32], one[2];
    const char *name = names_shown(var, one);
    int i, len = (int)strlen(name) + 3;

    strcpy(text, name);
    strcpy(text + len - 3, " = ");
    for(i = 0; i < n && len < (int)sizeof text - 32; i++) {
        if(i > 0) {
            strcpy(text + len, ", ");
            len += 2;
        }
        num_text(r[i], 6, text + len);
        len += (int)strlen(text + len);
    }
    strcpy(text + len, " (numeric)");
    return ans_text(text, 0);
}

/* a fraction whose bottom is exactly 0, bottoms without letters get worked out (2-2) */
static bool zero_bottom(pcas_ast_t *e) {
    pcas_ast_t *c, *b;
    double v;
    bool zero = false;

    if(e == NULL || e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_DIV) && ast_ChildLength(e) == 2) {
        b = ast_ChildGet(e, 1);
        if(b->type == NODE_NUMBER)
            zero = mp_rat_compare_zero(b->op.num) == 0;
        else if(approx_double(b, &v) && v > -1e-9 && v < 1e-9) {
            b = ast_Copy(b);
            simplify(b, SIMP_ALL);
            zero = b != NULL && b->type == NODE_NUMBER && mp_rat_compare_zero(b->op.num) == 0;
            ast_Cleanup(b);
        }
        if(zero)
            return true;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(zero_bottom(c))
            return true;
    return false;
}

static void run_solve(char *src) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL }, *e, *rhs;
    char shown, rel;
    Symbol var;
    const char *why = read_equation(src, &e, &rhs, &var, &shown, &rel);
    clock_t start;
    unsigned long ms;
    double num[NUMERIC_MAX];
    int n, i, found = 0;
    bool letters;

    if(why != NULL) {
        push_message(why, 0);
        return;
    }

    /* a = b  ->  a - b = 0 */
    if(rhs != NULL)
        e = ast_MakeBinary(OP_ADD, e, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), rhs));

    if(zero_bottom(e)) {
        push_message("undefined, divides by 0", 0);
        ast_Cleanup(e);
        return;
    }
    if(setting_angle == ANGLE_DEGREES)
        e = degrees_in(e);
    if(rel != 0) {
        ineq_run(e, var, shown, rel);
        ast_Cleanup(e);
        return;
    }
    start = clock();
    n = solve_ex(e, var, roots, true);
    if(n > 0 && setting_trig == TRIG_ONE_TURN) {
        pcas_ast_t *hi = setting_angle == ANGLE_DEGREES
                         ? ast_MakeInt(360)
                         : ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_PI));

        n = solve_in_range(roots, n, hi);
        ast_Cleanup(hi);
    }
    if(n == SOLVE_UNKNOWN && !pcas_cancelled && setting_angle != ANGLE_DEGREES) /* last resort, labelled */
        found = solve_numeric(e, var, num, NUMERIC_MAX);
    ms = (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC);
    letters = n == SOLVE_UNKNOWN && e != NULL && has_other_letter(e, var); /*e is gone after an oom*/
    ast_Cleanup(e);

    if(pcas_cancelled)
        push_message(pcas_oom ? "no memory" : "break", ms);
    else if(n == SOLVE_UNKNOWN && found >= NUMERIC_MAX) /* sqrt(x^2) = x is every x past 0, the first 8 aren't an answer */
        push_message("8 or more roots", ms);
    else if(n == SOLVE_UNKNOWN && found > 0)
        push_ans(numeric_ans(shown, num, found), NULL, ms);
    else if(n == SOLVE_UNKNOWN)
        push_message(letters ? "can't solve with letters in it" : "no solution", ms);
    else if(n == SOLVE_ALL)
        push_ans(ans_text("true", 0), NULL, ms);
    else if(n == 0)
        push_ans(ans_text("false", 0), NULL, ms);
    else {
        for(i = 0; i < n; i++)
            if(has_other_letter(roots[i], var)) { /*(b^2 - a^2)/(2b - 2a) shares a factor*/
                cancel_fractions(roots[i]);
                simplify(roots[i], SIMP_ALL);
            }
        if(setting_angle == ANGLE_DEGREES)
            for(i = 0; i < n; i++)
                degrees_out(roots[i]);
        if(pcas_cancelled) /*the tidy above was cut off*/
            push_message(pcas_oom ? "no memory" : "break", ms);
        else
            push_ans(solutions_ans(shown, roots, n), NULL, ms);
    }

    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
}

/* steps page of asym(top/bottom) with vertical asymptotes and one horizontal: bottom = 0 solved, then the limit at infinity. no holes or slant, the rest get none */
static const char *asym_work(char *src) {
    pcas_ast_t *e, *zero, *far, *x, *l, *ends[2];
    steps_t *st, *scratch = work_scratch();
    asym_t a;
    Symbol var;
    char shown;
    const char *why;
    bool ok;

    if((e = read_f(src, "asym(f [,x])", &var, &shown, &why)) == NULL)
        return why;
    ok = isoptype(e, OP_DIV) && asym(e, var, &a);
    if(ok) {
        ok = !pcas_cancelled && a.nholes == 0 && a.nvert > 0 && a.slant == NULL && asym_ends(&a, ends) == 1;
        asym_free(&a);
    }
    zero = ast_MakeInt(0);
    far = ast_MakeSymbol(SYM_INF);
    x = ast_MakeSymbol((Symbol)var);
    st = work_prepare();
    steps_rule(steps_expr(st, ast_Copy(e)), "vertical: the bottom is 0");
    ok = ok && zero != NULL && far != NULL && x != NULL && steps_eq(st, ast_Copy(ast_ChildGet(e, 1)), ast_Copy(zero)) != NULL
         && steps_solve(ast_ChildGet(e, 1), zero, var, METHOD_OPTIMAL, scratch) && steps_append(st, scratch);
    if(ok) {
        steps_rule(&st->line[st->n - 1], "horizontal: the limit at infinity");
        l = lim(e, x, far, 0);
        ok = l != NULL && steps_expr(st, ast_Copy(l)) != NULL && steps_limit(l, scratch) && steps_append(st, scratch);
        ast_Cleanup(l);
    }
    ast_Cleanup(zero);
    ast_Cleanup(far);
    ast_Cleanup(x);
    ast_Cleanup(e);
    if(!ok || st->n < 2) {
        steps_free(st);
        return "no steps";
    }
    steps_shown(st);
    return work_open_prepared();
}

/*
    asym(f [,x]). holes and asymptotes, a line for each kind it
    actually has. writes into src, see read_f
*/
static void run_asym(char *src) {
    pcas_ast_t *e;
    asym_t a;
    pcas_ast_t *ends[2];
    char shown;
    Symbol var;
    clock_t start;
    unsigned long ms;
    int ne;
    bool ok;
    ans_t *col;
    const char *why;

    e = read_f(src, "asym(f [,x])", &var, &shown, &why);
    if(e == NULL) {
        push_ans(NULL, why, 0);
        return;
    }
    start = clock();
    ok = asym(e, var, &a);
    ms = (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC);
    ast_Cleanup(e);

    if(pcas_cancelled) {
        push_message(pcas_oom ? "no memory" : "break", ms);
        asym_free(&a);
        return;
    }
    if(!ok) {
        push_message("bottom=0: no solution", ms);
        return;
    }
    ne = asym_ends(&a, ends);
    if(a.nholes == 0 && a.nvert == 0 && ne == 0 && a.slant == NULL) {
        push_ans(ans_text("none", 0), NULL, ms);
        return;
    }

    col = ans_col(0);
    if(a.nholes > 0)
        ans_add(col, labelled_ans(a.nholes > 1 ? "holes" : "hole", solutions_ans(shown, a.holes, a.nholes)));
    if(a.nvert > 0)
        ans_add(col, labelled_ans("vertical", solutions_ans(shown, a.vert, a.nvert)));
    if(ne > 0) /* one when both ends match, else the left then the right */
        ans_add(col, labelled_ans("horizontal", solutions_ans('y', ends, ne)));
    if(a.slant != NULL) {
        pcas_ast_t *slants[2] = { a.slant, a.slant2 };

        ans_add(col, labelled_ans(a.slant2 != NULL ? "slants" : "slant", solutions_ans('y', slants, a.slant2 != NULL ? 2 : 1)));
    }
    push_ans(col, NULL, ms);
    asym_free(&a);
}

/* x >= 2, one side of a domain() answer. rel is one character, the font has >= and <= */
static ans_t *bound_ans(char var, char rel, pcas_ast_t *v) {
    char one[2], op[2] = { rel, '\0' };
    ans_t *row = ans_row(0);

    ans_add(row, ans_text(names_shown(var, one), 0));
    ans_add(row, ans_space(1));
    ans_add(row, ans_text(op, 0));
    ans_add(row, ans_space(1));
    ans_add(row, value_ans(v));
    return row;
}

/* steps page of domain(sqrt(u)) or domain(ln(u)), u whatever steps_ineq reads. other functions get none */
static const char *domain_work(char *src) {
    pcas_ast_t *e, *u, *zero;
    Symbol var;
    char shown;
    const char *why;
    double p;
    bool root, ok;
    steps_t *st, *scratch = work_scratch();
    step_t *line;

    if((e = read_f(src, "domain(f [,x])", &var, &shown, &why)) == NULL)
        return why;
    u = NULL;
    root = true;
    if(isoptype(e, OP_ROOT) && is_ast_int(ast_ChildGet(e, 0), 2))
        u = ast_ChildGet(e, 1);
    else if(isoptype(e, OP_POW) && approx_double(ast_ChildGet(e, 1), &p) && p == 0.5)
        u = ast_ChildGet(e, 0);
    else if(isoptype(e, OP_LOG) && ast_ChildGet(e, 0)->type == NODE_SYMBOL && ast_ChildGet(e, 0)->op.symbol == SYM_EULER) {
        u = ast_ChildGet(e, 1);
        root = false;
    }
    if(u == NULL || !has_symbol(u, var)) {
        ast_Cleanup(e);
        return "no steps";
    }
    zero = ast_MakeInt(0);
    st = work_prepare();
    steps_rule(steps_expr(st, ast_Copy(e)), root ? "sqrt(u) needs u >= 0" : "ln(u) needs u > 0");
    ok = zero != NULL && (line = steps_eq(st, ast_Copy(u), ast_Copy(zero))) != NULL;
    if(ok) { /* steps_ineq starts its own page, its first line is the one this ends on */
        line->eq[0].rel = root ? 'g' : '>';
        ok = steps_ineq(u, zero, line->eq[0].rel, var, scratch) && steps_append(st, scratch);
    }
    ast_Cleanup(zero);
    ast_Cleanup(e);
    if(!ok || st->n < 2) {
        steps_free(st);
        return "no steps";
    }
    steps_shown(st);
    return work_open_prepared();
}

/*
    domain(f [,x]). a line per bound, then the single values that
    are out. read_f like asym
*/
static void run_domain(char *src) {
    pcas_ast_t *e;
    domain_t d;
    char shown;
    Symbol var;
    clock_t start;
    unsigned long ms;
    bool ok, letters;
    ans_t *col;
    const char *why;

    if((e = read_f(src, "domain(f [,x])", &var, &shown, &why)) == NULL) {
        push_ans(NULL, why, 0);
        return;
    }

    start = clock();
    ok = domain(e, var, &d);
    ms = (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC);
    if(ok && !d.empty && d.partial && d.lower == NULL && d.upper == NULL && d.nholes == 0 && !pcas_cancelled) { /* ln(x^2 - 1) is two rays, domain() only holds one interval */
        const char *fail = NULL;

        col = ineq_domain_ans(e, var, shown, &fail);
        if(col != NULL) {
            ast_Cleanup(e);
            domain_free(&d);
            push_ans(col, fail, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
            return;
        }
    }
    letters = e != NULL && has_other_letter(e, var); /*e is gone after an oom*/
    ast_Cleanup(e);

    if(pcas_cancelled) {
        push_message(pcas_oom ? "no memory" : "break", ms);
        domain_free(&d);
        return;
    }
    if(!ok) {
        push_message("bottom: always 0", ms);
        return;
    }
    if(d.empty) {
        char none[] = "no real x";

        none[8] = shown;
        push_ans(ans_text(none, 0), NULL, ms);
        domain_free(&d);
        return;
    }
    if(d.lower == NULL && d.upper == NULL && d.nholes == 0) {
        /* "all reals (and maybe more)" would be a lie the other way round */
        if(d.partial)
            push_message(letters ? "can't solve with letters in it" : "no solution", ms);
        else
            push_ans(ans_text("all reals", 0), NULL, ms);
        return;
    }

    col = ans_col(0);
    if(d.lower != NULL && d.upper != NULL && ast_Compare(d.lower, d.upper)) {
        /* sqrt(x-2)+sqrt(2-x), one point. open on either side and domain() already said empty */
        ans_add(col, bound_ans(shown, '=', d.lower));
    } else if(d.lower != NULL && d.upper != NULL) {
        ans_add(col, ineq_row(shown, d.lower, !d.lower_open, d.upper, !d.upper_open)); /* 1 < x < 5 on one row */
    } else {
        if(d.lower != NULL)
            ans_add(col, bound_ans(shown, d.lower_open ? '>' : CH_GE, d.lower));
        if(d.upper != NULL)
            ans_add(col, bound_ans(shown, d.upper_open ? '<' : CH_LE, d.upper));
    }
    if(d.nholes > 0)
        ans_add(col, labelled_ans("except", solutions_ans(shown, d.holes, d.nholes)));
    if(d.partial)
        ans_add(col, ans_text("(and maybe more)", 0));
    push_ans(col, NULL, ms);
    domain_free(&d);
}

/* 12 = 6*2, 23x = 22x, x + 1 > x: true when it holds for every x, with a point it fails at when it doesn't */
static void run_truth(char *src) {
    pcas_ast_t *l, *r;
    Symbol var;
    char shown, sign, rel, detail[96] = "";
    const char *why = read_equation(src, &l, &r, &var, &shown, &sign);
    ans_t *col;
    truth_t t;
    clock_t start;
    int res, j, used = 0;

    if(why != NULL || r == NULL) {
        ast_Cleanup(l);
        push_message(why != NULL ? why : "no = here", 0);
        return;
    }
    if(setting_angle == ANGLE_DEGREES) {
        l = degrees_in(l);
        r = degrees_in(r);
    }
    rel = sign == CH_LE ? 'l' : sign == CH_GE ? 'g' : sign == 0 ? '=' : sign;
    start = clock();
    res = truth_of(l, r, rel, &t);
    ast_Cleanup(l);
    ast_Cleanup(r);
    if(pcas_cancelled) {
        push_message(pcas_oom ? "no memory" : "break", 0);
        return;
    }
    if(res == TRUTH_FALSE && t.nvars > 0) { /* x = 1, y = 1/2 */
        for(j = 0; j < t.nvars && used < (int)sizeof detail - 32; j++) {
            if(j > 0) {
                strcpy(detail + used, ", ");
                used += 2;
            }
            detail[used++] = (char)(t.var[j] - 'A' + 'a');
            strcpy(detail + used, " = ");
            used += 3 + int_text(detail + used + 3, t.num[j]);
            if(t.den[j] != 1) {
                detail[used++] = '/';
                used += int_text(detail + used, t.den[j]);
            }
        }
    } else if(res == TRUTH_TRUE && t.points > 0) {
        strcpy(detail, "checked at ");
        used = 11 + int_text(detail + 11, t.points);
        strcpy(detail + used, " points, not a proof");
    }
    col = ans_col(0);
    ans_add(col, ans_text(res == TRUTH_TRUE ? "true" : res == TRUTH_FALSE ? "false" : "undecided", 0));
    if(detail[0] != '\0')
        ans_add(col, ans_text(detail, 0));
    push_ans(col, NULL, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
}

/* two equations where one gives a letter in closed form: put it in the other and solve that numerically, e^x = y and y = x + 2. found sets go in nv as the values of vars[0] and vars[1] */
static int system_numeric(pcas_ast_t **eqs, const Symbol *vars, double nv[][2], int max) {
    int v, i, j, n, found = 0;

    for(i = 0; i < 2 && found == 0; i++) {
        for(v = 0; v < 2 && found == 0; v++) {
            pcas_ast_t *roots[SOLVE_MAX] = { NULL }, *sv = ast_MakeSymbol(vars[v]), *sw = ast_MakeSymbol(vars[1 - v]), *e = ast_Copy(eqs[1 - i]);
            double wv[NUMERIC_MAX], xv;

            n = sv != NULL && sw != NULL && e != NULL ? solve_ex(eqs[i], vars[v], roots, false) : SOLVE_UNKNOWN;
            if(n == 1 && !has_symbol(roots[0], vars[v]) && has_symbol(roots[0], vars[1 - v])) {
                substitute(e, sv, roots[0]);
                n = solve_numeric(e, vars[1 - v], wv, max < NUMERIC_MAX ? max : NUMERIC_MAX);
                for(j = 0; j < n && found < max; j++)
                    if(number_at(roots[0], sw, wv[j], &xv)) {
                        nv[found][v] = xv;
                        nv[found][1 - v] = wv[j];
                        found++;
                    }
            }
            for(j = 0; j < SOLVE_MAX; j++)
                ast_Cleanup(roots[j]);
            ast_Cleanup(sv);
            ast_Cleanup(sw);
            ast_Cleanup(e);
        }
    }
    return found;
}

static void run_system(char *src) {
    pcas_ast_t *eqs[SYSTEM_MAX] = { NULL }, *out[SYSTEM_SETS][SYSTEM_MAX] = { { NULL } };
    char shown[SYSTEM_MAX];
    Symbol vars[SYSTEM_MAX];
    clock_t start;
    unsigned long ms;
    int n = 0, i, k, got, found = 0;
    double nv[NUMERIC_MAX][2];
    ans_t *row, *col;
    const char *why = read_system(src, eqs, vars, shown, &n);

    if(why != NULL) {
        push_message(why, 0);
        return;
    }

    start = clock();
    got = solve_system(eqs, n, vars, out);
    if(got == SOLVE_UNKNOWN && n == 2 && !pcas_cancelled && setting_angle != ANGLE_DEGREES) /* last resort, labelled */
        found = system_numeric(eqs, vars, nv, NUMERIC_MAX);
    ms = (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC);
    for(i = 0; i < n; i++)
        ast_Cleanup(eqs[i]);
    for(k = 0; k < got && !pcas_cancelled; k++) /* (4a - 2b)/6 shares a 2 */
        for(i = 0; i < n; i++)
            if(out[k][i] != NULL && has_other_letter(out[k][i], vars[i])) {
                cancel_fractions(out[k][i]);
                simplify(out[k][i], SIMP_ALL);
            }

    if(pcas_cancelled)
        push_message(pcas_oom ? "no memory" : "break", ms);
    else if(got == SOLVE_UNKNOWN && found > 0) {
        col = ans_col(0);
        for(k = 0; k < found; k++) {
            char text[96], one[2]; /* 2 names of 8, 2 numbers of up to 23, 18 of glue */
            int len = 0;

            for(i = 0; i < 2; i++) {
                strcpy(text + len, names_shown(shown[i], one));
                len += (int)strlen(text + len);
                strcpy(text + len, " = ");
                len += 3;
                num_text(nv[k][i], 6, text + len);
                len += (int)strlen(text + len);
                if(i == 0) {
                    strcpy(text + len, ", ");
                    len += 2;
                }
            }
            strcpy(text + len, " (numeric)");
            ans_add(col, ans_text(text, 0));
        }
        push_ans(col, NULL, ms);
    } else if(got == SOLVE_UNKNOWN)
        push_message("no solution", ms);
    else if(got == SOLVE_ALL)
        push_message("system: same equation", ms);
    else if(got == 0)
        push_ans(ans_text("false", 0), NULL, ms);
    else {
        /* one line per solution set, an "or" line between them like the nspire */
        col = ans_col(0);
        for(k = 0; k < got && k < SYSTEM_SETS; k++) {
            if(k > 0)
                ans_add(col, ans_text("or", 0));
            row = ans_row(0);
            for(i = 0; i < n; i++) {
                char name[2] = { shown[i], '\0' };

                if(i > 0) {
                    ans_add(row, ans_text(",", 0));
                    ans_add(row, ans_space(2));
                }
                ans_add(row, ans_text(name, 0));
                ans_add(row, ans_space(1));
                ans_add(row, ans_text("=", 0));
                ans_add(row, ans_space(1));
                ans_add(row, value_ans(out[k][i]));
            }
            ans_add(col, row);
        }
        push_ans(col, NULL, ms);
    }
    for(k = 0; k < SYSTEM_SETS; k++)
        for(i = 0; i < n; i++)
            ast_Cleanup(out[k][i]);
}

/* src, or the written out form of its integral( and limit( calls (src freed) */
static char *calls_forms(char *src) {
    char *r = args_calls(src);

    if(r == NULL)
        return src;
    free(src);
    return r;
}

/* usage for a command typed with empty brackets, the rest say it themselves on an empty line */
static const char *bare_usage(const char *cmd) {
    static const struct { const char *name, *usage; } table[] = {
        { "expand", "expand(f)" }, { "factor", "factor(f), a whole number gives primes" }, { "eval", "eval(f)" },
        { "asym", "asym(f [,x])" }, { "domain", "domain(f [,x])" }, IF_RANGE({ "range", "range(f [,x])" },)
        IF_SLOPE({ "slope", "slope((x1,y1),(x2,y2))" },) IF_DIST({ "dist", "dist((x1,y1),(x2,y2))" },)
        IF_MID({ "mid", "mid((x1,y1),(x2,y2))" },) IF_PAR({ "par", "par(m, (x1,y1))" },)
        IF_PERP({ "perp", "perp(m, (x1,y1))" },) IF_FROMROOTS({ "fromroots", "fromroots(r1, r2, ... [,x])" },)
        IF_INVERSE({ "inverse", "inverse(f [,x])" },) IF_DISCRIMINANT({ "discriminant", "discriminant(f [,x])" },) IF_PARABOLA({ "parabola", "parabola(r1, r2, vy)" },) IF_APART({ "apart", "apart(f [,x])" },) IF_DIVIDE({ "divide", "divide(p, q [,x])" },) IF_AMPLITUDE({ "amplitude", "amplitude(f [,x])" },)
        IF_CIRCLE({ "circle", "circle(r)" },) IF_SQUARE({ "square", "square(s)" },) IF_SPHERE({ "sphere", "sphere(r)" },) IF_CUBE({ "cube", "cube(s)" },) IF_POLYGON({ "polygon", "polygon(n)" },)
        IF_CRITICAL({ "critical", "critical(f [,x])" },) IF_EXTREMA({ "extrema", "extrema(f [,x])" },) IF_INFLECT({ "inflect", "inflect(f [,x])" },) IF_INCREASING({ "increasing", "increasing(f [,x])" },)
        IF_SUM({ "sum", "sum(f, a<=k<=b)" },) IF_PRODUCT({ "product", "product(f, a<=k<=b)" },)
        IF_RADIUS({ "radius", "radius(f, k, x [,from])" },) IF_PIECEWISE({ "piecewise", "piecewise(f1, c1, f2, c2, ... [,x=v])" },)
    };
    int i;

    for(i = 0; i < (int)(sizeof table / sizeof table[0]); i++)
        if(strcmp(cmd, table[i].name) == 0)
            return table[i].usage;
    return NULL;
}

/* an = that isn't the second half of <= or >= */
static bool has_equals(const char *s) {
    char prev = '\0';

    for(; *s != '\0'; prev = *s++)
        if(*s == '=' && prev != '<' && prev != '>')
            return true;
    return false;
}

/* commands that let an = through: conics (the equation), piecewise (x=v and conditions), implicit, volume (y=c), and the ones that take x = a for a point */
static bool takes_equals(const char *cmd) {
    static const char *const names[] = { IF_ELLIPSE("ellipse",) IF_HYPERBOLA("hyperbola",) IF_PIECEWISE("piecewise",) IF_IMPLICIT("implicit",) IF_VOLUME("volume",) IF_TANGENT("tangent",) IF_NORMAL("normal",) IF_SUBST("subst",) IF_TAYLOR("taylor",) IF_LINEAR("linear",) IF_NEWTON("newton",) IF_CONTINUOUS("continuous",) IF_DELTA("delta",) IF_DEFINITION("definition",) IF_SUM("sum",) IF_PRODUCT("product",) IF_INITIAL("initial",) IF_GIVEN("given",) };
    int i;

    for(i = 0; i < (int)(sizeof names / sizeof names[0]); i++)
        if(strcmp(cmd, names[i]) == 0)
            return true;
    return false;
}

/* what a worked out call depends on: the command, its argument, the mode settings and the stored names (any save counts as a change) */
static unsigned long run_key(const char *cmd, const char *src) {
    unsigned char b[SETTINGS_BYTES];
    unsigned long h = 2166136261UL; /* FNV-1a */
    const char *p;
    int i;

    settings_pack(b);
    for(i = 0; i < SETTINGS_BYTES; i++)
        h = ((h ^ b[i]) * 16777619UL) & 0xffffffffUL;
    h = ((h ^ (names_version & 0xff)) * 16777619UL) & 0xffffffffUL;
    h = ((h ^ ((names_version >> 8) & 0xff)) * 16777619UL) & 0xffffffffUL;
    for(p = cmd != NULL ? cmd : ""; *p != '\0'; p++)
        h = ((h ^ (unsigned char)*p) * 16777619UL) & 0xffffffffUL;
    h = ((h ^ 0xff) * 16777619UL) & 0xffffffffUL;
    for(p = src; *p != '\0'; p++)
        h = ((h ^ (unsigned char)*p) * 16777619UL) & 0xffffffffUL;
    return h | 1; /* 0 means no key */
}

/* a /0 or /(0) in a command's text, the commands read their own arguments so zero_bottom never sees them */
static bool literal_zero_bottom(const char *src) {
    const char *p, *q;

    for(p = strchr(src, '/'); p != NULL; p = strchr(p + 1, '/')) {
        if(p[1] == '(') {
            if(p[2] == '0' && p[3] == ')')
                return true;
            continue;
        }
        q = p + 1;
        if(q[0] == '0' && !isdigit((unsigned char)q[1]) && q[1] != '.' && q[1] != '!')
            return true;
    }
    return false;
}

/* parse what's in line, run the command or a simplify with the form on top, push
   the answer. true if something got pushed (the caller clears the line then). shown is the line
   the history keeps, line is the one that gets worked out (the same, or a copy with the inner
   commands' answers in it) */
static bool run_one(editor_t *line, editor_t *shown) {
    const char *cmd;
    char *src;
    pcas_error_t err;
    pcas_ast_t *e;
    clock_t start;
    bool primes = false, indefinite;
    double number;

    if(ed_is_empty(line))
        return false;
    core.running = shown;
    host_decimal(form_get() == FORM_DECIMAL);
    ed_fold_command(line);  /* solve( typed out counts the same as picked */
    cmd = ed_command(line);

    /* f(x)=body defines f, it isn't an equation to check */
    {
        bool handled;
        const char *err = names_define_line(line->root, &handled);

        if(handled) {
            if(err != NULL) {
                core.status = err;
                return false;
            }
            push_message("stored", 0);
            if(!names_save())
                core.status = "stored, not saved";
            return true;
        }
    }

    /* var(rate) declares a variable */
    {
        bool handled;
        const char *err = names_declare_line(line->root, &handled);

        if(handled) {
            if(err != NULL) {
                core.status = err;
                return false;
            }
            push_message("variable", 0);
            return true;
        }
    }

    /* a line with the sto arrow only stores (or deletes), nothing gets run */
    {
        int arrow = ed_row_find_char(line->root, CH_STO);

        if(arrow >= 0) {
            bool deleted;
            const char *err = names_store_line(line->root, arrow, &deleted);

            if(err != NULL) {
                core.status = err;
                return false;
            }
            push_message(deleted ? "deleted" : "stored", 0);
            if(!names_save())
                core.status = "store: not saved";
            return true;
        }
    }

    /* solving for a variable that has a value makes no sense, and would quietly
       solve for 5. bold = not symbolic, consistently */
    if(cmd != NULL && (strcmp(cmd, "solve") == 0 || strcmp(cmd, "roots") == 0)) {
        const ed_row_t *arg = ed_command_row(line);
        int comma = arg != NULL ? ed_row_find_last(arg, ',') : -1;
        char var[NAME_LEN + 1];

        if(comma >= 0 && ed_row_word(arg, comma + 1, var, NAME_LEN) == 1 && names_is_stored_letter(var[0])) {
            static char msg[16];

            strcpy(msg, "x: stored");
            msg[0] = var[0];
            core.status = msg;
            return false;
        }
    }

    src = cmd != NULL ? ed_command_arg(line) : ed_to_engine(line);
    if(src == NULL && cmd != NULL && ed_command_empty(line)) {
        const char *usage = bare_usage(cmd);

        if(usage != NULL) {
            push_message(usage, 0);
            return true;
        }
        src = calloc(1, 1);
    }
    if(src == NULL) {
        core.status = ed_error != NULL ? ed_error : "empty box";
        return false;
    }
    if(cmd == NULL)
        src = calls_forms(src);

    /* no nesting commands yet, expand(...) has to be the whole line (todo, ugh) */
    if(ed_has_command(src)) {
        free(src);
        core.status = "command: whole line";
        return false;
    }

    /* the same call as an earlier answer, nothing to work out */
    history_key = run_key(cmd, src);
    if(history_again(history_key)) {
        free(src);
        return true;
    }

    if(cmd != NULL && literal_zero_bottom(src)) {
        free(src);
        push_message("undefined, divides by 0", 0);
        return true;
    }

    /* roots(p, x) is solve(p = 0, x), which is what solve does without an = anyway */
    if(cmd != NULL && (strcmp(cmd, "solve") == 0 || strcmp(cmd, "roots") == 0)) {
        run_solve(src);
        free(src);
        return true;
    }
    if(cmd != NULL && strcmp(cmd, "asym") == 0) {
        run_asym(src);
        free(src);
        return true;
    }
    if(cmd != NULL && strcmp(cmd, "domain") == 0) {
        run_domain(src);
        free(src);
        return true;
    }
    if(cmd != NULL && strcmp(cmd, "system") == 0) {
        run_system(src);
        free(src);
        return true;
    }
    if(cmd == NULL && (strpbrk(src, "=<>") != NULL || strchr(src, CH_LE) != NULL || strchr(src, CH_GE) != NULL)) {
        run_truth(src);
        free(src);
        return true;
    }
    if(has_equals(src) && !takes_equals(cmd)) {
        free(src);
        core.status = "no = here";
        return false;
    }
    if(commands_run(cmd, src)) {
        free(src);
        return true;
    }

    e = parse((const uint8_t *)src, strlen(src), str_table, &err);
    free(src);

    if(err != E_SUCCESS || e == NULL) {
        push_message(error_text[err], 0);
        return true;
    }
    if(setting_angle == ANGLE_DEGREES)
        e = degrees_in(e);

    if(zero_bottom(e)) {
        push_message("undefined, divides by 0", 0);
        ast_Cleanup(e);
        return true;
    }
    start = clock();
    indefinite = isoptype(e, OP_INTEGRAL) && ast_ChildLength(e) == 2;

    /* same steps PineappleCAS's own UI does for each command, no need to be clever */
    if(cmd != NULL && strcmp(cmd, "expand") == 0) {
        simplify(e, SIMP_BASIC);
        expand(e, EXP_ALL);
        simplify(e, SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS);
    } else if(cmd != NULL && strcmp(cmd, "factor") == 0) {
        /* primes come back in order, no canonical form. its sort puts the 5 of 2^3*3^2*5 first and 2^2*3^2 becomes (2*3)^2 */
        primes = factor_command(e);
    } else if(cmd != NULL && strcmp(cmd, "eval") == 0) {
        simplify(e, form_simp());
        eval(e, EVAL_ALL);
        simplify(e, SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS);
    } else {
        /* before simplify splits the fractions apart */
        cancel_fractions(e);
        simplify(e, form_simp());
        form_apply(e);
    }
    if(!primes)
        simplify_canonical_form(e, form_canon());
    if(!pcas_cancelled && zero_bottom(e)) { /* deriv(1/x,x,0) */
        push_message("undefined, divides by 0", 0);
        ast_Cleanup(e);
        return true;
    }
    if(setting_angle == ANGLE_DEGREES)
        degrees_out(e);
    if(indefinite && !pcas_cancelled && !has_operator(e, OP_INTEGRAL)) /* an antiderivative, + C last as written */
        e = ast_MakeBinary(OP_ADD, e, ast_MakeSymbol(SYM_C));
#ifdef COMPILE_PC
    /* FLX_DUMP=1 prints the tree that's about to be drawn, for poking at the pipeline */
    if(getenv("FLX_DUMP") != NULL)
        dbg_print_tree(e, 0);
#endif

    /* no antiderivative: the number, labelled (not in degrees, the trig inside is in radians there) */
    if(!pcas_cancelled && setting_angle != ANGLE_DEGREES && integral_numeric(e, &number)) {
        push_ans(numeric_value_ans(number), NULL, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
        ast_Cleanup(e);
        return true;
    }

    /* cancelled (or out of memory): the tree is half simplified, nobody wants to see that lol */
    push_ans(pcas_cancelled ? NULL : ans_expr(ast_Copy(e), false),
         !pcas_cancelled ? NULL : pcas_oom ? "no memory" : "break",
         (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    ast_Cleanup(e);
    return true;
}

/* "0.5 (numeric)" as just the number, takes ans. NULL when there's no memory for it */
static ed_row_t *numeric_only(ed_row_t *ans) {
    char *text = ed_row_to_engine(ans), *tag;
    ed_row_t *num = ans;

    if(text != NULL && (tag = strstr(text, "(numeric)")) != NULL) {
        *tag = '\0';
        num = row_from_text(text);
        ed_row_free(ans);
    }
    free(text);
    return num;
}

/* each command inside the line worked out, innermost first, its answer in brackets where it was */
static bool run_inner(editor_t *work, editor_t *shown) {
    ed_row_t *row, *one, *ans;
    editor_t in;
    const char *msg;
    int idx;
    bool ok;

    while(ed_inner_command(work, &row, &idx)) {
        one = ed_item_row(row, idx);
        ed_init(&in);
        ok = one != NULL && ed_load(&in, one, true);
        ed_row_free(one);
        if(!ok) {
            ed_free(&in);
            core.status = "no memory";
            return false;
        }
        history_capture(true);
        ok = run_one(&in, &in);
        history_key = 0;
        ans = history_captured(&msg);
        history_capture(false);
        core.running = shown;
        ed_free(&in);
        if(ans == NULL) {
            if(ok)
                core.status = msg != NULL ? msg : "inner: no value";
            return false;
        }
        ans = numeric_only(ans);
        ok = ans != NULL && ed_item_replace(row, idx, ans);
        ed_row_free(ans);
        if(!ok) {
            core.status = "no memory";
            return false;
        }
    }
    return true;
}

bool run_line(editor_t *line) {
    editor_t work;
    ed_row_t *row;
    int idx;
    bool ok;

    if(!ed_is_empty(line))
        ed_fold_command(line); /* typed brackets become commands first, so the inner ones are there to find */
    if(ed_is_empty(line) || !ed_inner_command(line, &row, &idx)) {
        ok = run_one(line, line);
        history_key = 0;
        return ok;
    }
    core.running = line;
    ed_init(&work);
    if(!ed_load(&work, line->root, true)) {
        ed_free(&work);
        core.status = "no memory";
        return false;
    }
    ok = run_inner(&work, line) && run_one(&work, line);
    history_key = 0;
    ed_free(&work);
    return ok;
}

void evaluate(void) {
    if(run_line(&core.ed))
        line_done();
}

/* the steps page for the answer highlighted when the menu opened, or the last one. solve(, system(, expand(, factor(, tangent( and its kin, sum(, average( and the other applied ones, given(, d/dx, limit( and integral( */
void show_steps(void) {
    int at = core.menu_from >= 0 ? core.menu_from : history_len - 1;
    const char *cmd;
    char *src;

    if(at < 0 || !ed_load(&core.view, history[at].row, true)) {
        core.status = "no steps";
        return;
    }
    cmd = ed_command(&core.view);
    if(cmd != NULL && (strcmp(cmd, "expand") == 0 || strcmp(cmd, "factor") == 0)) {
        pcas_error_t err;
        pcas_ast_t *e;

        src = ed_command_arg(&core.view);
        e = src != NULL ? args_parse_deg(src, &err) : NULL;
        free(src);
        if(e == NULL) {
            core.status = "no steps";
            return;
        }
        core.status = work_open_expr(strcmp(cmd, "expand") == 0 ? 'e' : 'f', e);
        return;
    }
    if(cmd != NULL && calc1_has(cmd)) {
        src = ed_command_arg(&core.view);
        core.status = src != NULL ? calc1_work(cmd, src) : "no steps";
        free(src);
        return;
    }
    if(cmd != NULL && series_has(cmd)) {
        src = ed_command_arg(&core.view);
        core.status = src != NULL ? series_work(cmd, src) : "no steps";
        free(src);
        return;
    }
    if(cmd != NULL && polyfn_has(cmd)) {
        src = ed_command_arg(&core.view);
        core.status = src != NULL ? polyfn_work(cmd, src) : "no steps";
        free(src);
        return;
    }
    if(cmd != NULL && strcmp(cmd, "asym") == 0) {
        src = ed_command_arg(&core.view);
        core.status = src != NULL ? asym_work(src) : "no steps";
        free(src);
        return;
    }
    if(cmd != NULL && strcmp(cmd, "domain") == 0) {
        src = ed_command_arg(&core.view);
        core.status = src != NULL ? domain_work(src) : "no steps";
        free(src);
        return;
    }
#ifndef FLX_NO_GIVEN
    if(cmd != NULL && strcmp(cmd, "given") == 0) {
        src = ed_command_arg(&core.view);
        core.status = src != NULL ? given_work(cmd, src) : "no steps";
        free(src);
        return;
    }
#endif
    if(applied_has(cmd)) {
        src = ed_command_arg(&core.view);
        core.status = src != NULL ? applied_work(cmd, src) : "no steps";
        free(src);
        return;
    }
    if(cmd == NULL) {
        /* d/dx(...), limit(...) or integral(...) is the whole line, or it isn't one */
        pcas_error_t err;
        pcas_ast_t *e;

        src = ed_to_engine(&core.view);
        src = src != NULL ? calls_forms(src) : NULL;
        e = src != NULL ? args_parse_deg(src, &err) : NULL; /* like run(), so the steps end at its answer */
        free(src);
        if(e != NULL) { /* anything but those 3 gets simplified a phase at a time */
            core.status = isoptype(e, OP_DERIV) || isoptype(e, OP_LIMIT) || isoptype(e, OP_INTEGRAL) ? work_open_calc(e) : work_open_expr('s', e);
            return;
        }
    }
    if(cmd == NULL || (strcmp(cmd, "solve") != 0 && strcmp(cmd, "roots") != 0 && strcmp(cmd, "system") != 0)) {
        core.status = "no steps";
        return;
    }
    src = ed_command_arg(&core.view);
    if(src == NULL) {
        core.status = "no steps";
        return;
    }
    core.status = strcmp(cmd, "system") == 0 ? work_open_system(src) : work_open(src);
    free(src);
}

/* switch form and redo the last answer in it. its input comes back out of the
   history and runs again from the scratch editor, so whatever's being typed is
   left alone */
void form_set(form_t f) {
    form_put(f);
    if(history_len == 0 || core.hist >= 0)
        return;
    if(ed_load(&core.view, history[history_len - 1].row, true)) {
        history_pop();
        host_busy_start();
        run_line(&core.view);
    }
}

/* [alpha][enter]. the last answer as a decimal just this once, the next one comes
   out in whatever form was on before (or exact once, if decimal is the form) */
void decimal_once(void) {
    form_t keep = form_get();

    form_set(keep == FORM_DECIMAL ? FORM_HAND : FORM_DECIMAL);
    form_put(keep);
}

/* the mode page's side of things (app.h) */
const char *form_label(void) {
    return form_get() == FORM_HAND ? "by hand" : form_name(form_get());
}

void form_next(void) {
    form_set((form_t)((form_get() + 1) % FORM_COUNT));
}

