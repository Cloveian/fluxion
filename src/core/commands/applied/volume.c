#ifndef FLX_NO_VOLUME

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/values.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"

#include <math.h>

/* volume( and its steps */

/* the roots of d strictly between lo and hi go on edge[*n..], taken over. false and a message when it can't. an identically 0 d adds none */
static bool edges_from(pcas_ast_t *d, Symbol var, double lo, double hi, pcas_ast_t **edge, int *n, const char **message) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL };
    int found = applied_roots_between(d, var, true, lo, hi, roots), i;

    if(found < 0 && found != SOLVE_ALL) {
        *message = has_other_letter(d, var) ? "f, g: numbers besides x" : "f=g: no solution";
        return false;
    }
    for(i = 0; i < found; i++)
        edge[(*n)++] = roots[i];
    return true;
}

/* a shell's |x - c| |f - g|. right is x past c, flip is f under g there */
static pcas_ast_t *shell_piece(pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *c, Symbol var, bool right, bool flip) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var);

    return ast_MakeBinary(OP_MULT, right ? minus(x, ast_Copy(c)) : minus(ast_Copy(c), x),
                          flip ? minus(ast_Copy(g), ast_Copy(f)) : minus(ast_Copy(f), ast_Copy(g)));
}

/* R^2 - r^2 for u = f - c and w = g - c. a curve each side of the axis is a disk of the bigger one */
static pcas_ast_t *washer_piece(pcas_ast_t *u, pcas_ast_t *w, double uv, double wv) {
    pcas_ast_t *uu = ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(2)), *ww = ast_MakeBinary(OP_POW, ast_Copy(w), ast_MakeInt(2));

    if(uv * wv < 0) {
        ast_Cleanup(uv * uv > wv * wv ? ww : uu);
        return uv * uv > wv * wv ? uu : ww;
    }
    return fabs(uv) > fabs(wv) ? minus(uu, ww) : minus(ww, uu);
}

/* the *dih*stance from e to the axis line c, written c - e when e is below it. just e (or -e) for c = 0 */
static pcas_ast_t *from_axis(pcas_ast_t *e, pcas_ast_t *c, bool below) {
    if(is_ast_int(c, 0))
        return below ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(e)) : ast_Copy(e);
    return below ? applied_typed_minus(ast_Copy(c), ast_Copy(e)) : applied_typed_minus(ast_Copy(e), ast_Copy(c));
}

/* steps page lead-in for a solid of revolution: radii (washer, disc) or radius and height (shells) with the formula. moves rec_base past them */
static void volume_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *c, Symbol var, bool shells, bool right, double uv, double wv) {
    pcas_ast_t *x, *fn[2] = { f, g };
    double val[2] = { uv, wv };
    step_t *l;
    int hi, lo;

    if(st->n > 0)
        return;
    if(shells) {
        x = ast_MakeSymbol((Symbol)var);
        l = steps_expr(st, from_axis(x, c, !right));
        ast_Cleanup(x);
        if(l != NULL) {
            l->as_is = true;
            steps_rule(l, "p = x - c");
            l = steps_expr(st, uv < 0 ? applied_typed_minus(ast_Copy(g), ast_Copy(f)) : applied_typed_minus(ast_Copy(f), ast_Copy(g)));
        }
        if(l != NULL) {
            l->as_is = true;
            steps_rule(l, "h = f - g");
            steps_rule(l, "V = 2 pi int p h dx");
        }
    } else {
        hi = fabs(uv) >= fabs(wv) ? 0 : 1;
        lo = 1 - hi;
        l = steps_expr(st, from_axis(fn[hi], c, val[hi] < 0));
        if(l != NULL)
            l->as_is = true;
        if(l != NULL && uv * wv > 0 && fabs(val[lo]) > 1e-12) {
            steps_rule(l, "R = f - c");
            l = steps_expr(st, from_axis(fn[lo], c, val[lo] < 0));
            if(l != NULL) {
                l->as_is = true;
                steps_rule(l, "r = g - c");
                steps_rule(l, "V = pi int (R^2 - r^2) dx");
            }
        } else if(l != NULL) {
            steps_rule(l, "R = f - c");
            steps_rule(l, "V = pi int R^2 dx");
        }
    }
    applied_rec_base = st->n;
}

/* u and w (f - c, g - c) with opposite signs somewhere. their signs only change at their own roots, so the middle of each gap between the edges says (b stands in for the last edge) */
static bool opposite_gap(pcas_ast_t *u, pcas_ast_t *w, Symbol var, pcas_ast_t **edge, int n, pcas_ast_t *b) {
    pcas_ast_t *mid, *uc, *wc;
    double uv, wv;
    bool found = false;
    int i;

    sort_roots(edge + 1, n - 1);
    edge[n] = b;
    for(i = 0; i < n && !found && !pcas_cancelled; i++) {
        mid = applied_gap_point(edge[i], edge[i + 1]);
        uc = value_at(u, var, mid);
        wc = value_at(w, var, mid);
        found = !approx_double(uc, &uv) || !approx_double(wc, &wv) || uv * wv < -1e-12; /* can't tell is opposite, the safe side */
        ast_Cleanup(mid);
        ast_Cleanup(uc);
        ast_Cleanup(wc);
    }
    return found;
}

/* f and g from a to b turned about axis = c (X or Y). the same letter as var is shells, the other washers. NULL and a message when it can't */
static ans_t *applied_volume(pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *c, Symbol var, char axis, const char **message) {
    pcas_ast_t *d[4], *edge[4 * SOLVE_MAX + 2], *mid, *u, *w, *piece, *total = NULL, *setup, *rest;
    double lo, hi, cv, from, to, uv, wv, mv;
    bool shells = axis == (char)var, ok = true, diverges;
    int kinds = shells ? 1 : 4, n = 1, roots, i;
    ans_t *col = NULL, *out;

    if(!applied_bound(a, &lo) || !applied_bound(b, &hi) || !approx_double(c, &cv)) {
        *message = "limits axis: numbers";
        return NULL;
    }
    if(lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    if(shells && cv > lo + 1e-9 && cv < hi - 1e-9) {
        *message = "axis: in region";
        return NULL;
    }
    d[0] = minus(ast_Copy(f), ast_Copy(g));
    if(!shells) {
        d[1] = minus(ast_Copy(f), ast_Copy(c));
        d[2] = minus(ast_Copy(g), ast_Copy(c));
        d[3] = ast_MakeBinary(OP_ADD, ast_Copy(d[1]), ast_Copy(d[2])); /* radii equal across the axis, outer one swaps there */
    }
    /* the radii only swap where they have opposite signs, so f - c and g - c keeping theirs skips d[3]'s root hunt (a cubic's, say) */
    kinds = shells ? 1 : 3;
    edge[0] = a;
    for(i = 0; i < kinds && ok; i++) {
        simplify(d[i], SIMP_ALL);
        ok = edges_from(d[i], var, lo, hi, edge, &n, message);
    }
    if(ok && !shells && opposite_gap(d[1], d[2], var, edge, n, b)) {
        simplify(d[3], SIMP_ALL);
        ok = edges_from(d[3], var, lo, hi, edge, &n, message);
    }
    roots = n;
    if(ok) {
        sort_roots(edge + 1, roots - 1);
        edge[n++] = b;
    }
    /* a gap at a time, the sings read off in the middle of it */
    for(i = 0; ok && i + 1 < n && !pcas_cancelled; i++) {
        if(!applied_bound(edge[i], &from) || !applied_bound(edge[i + 1], &to) || to - from < 1e-12)
            continue;
        mid = applied_gap_point(edge[i], edge[i + 1]);
        u = value_at(d[shells ? 0 : 1], var, mid);
        w = shells ? NULL : value_at(d[2], var, mid);
        if(!approx_double(u, &uv) || (w != NULL && !approx_double(w, &wv)) || !approx_double(mid, &mv)) {
            *message = "order: undecided";
            ok = false;
        } else {
            if(applied_rec != NULL && n == 2)
                volume_note(applied_rec, f, g, c, var, shells, mv > cv, uv, wv);
            piece = shells ? shell_piece(f, g, c, var, mv > cv, uv < 0) : washer_piece(d[1], d[2], uv, wv);
            piece = applied_integral_of(piece, var, edge[i], edge[i + 1]);
            total = total == NULL ? piece : ast_MakeBinary(OP_ADD, total, piece);
        }
        ast_Cleanup(mid);
        ast_Cleanup(u);
        ast_Cleanup(w);
    }
    for(i = 1; i < roots; i++)
        ast_Cleanup(edge[i]);
    for(i = 0; i < (shells ? 1 : 4); i++)
        ast_Cleanup(d[i]);
    if(!ok || total == NULL) {
        ast_Cleanup(total);
        return NULL;
    }
    rest = ast_Copy(total);
    simplify(rest, SIMP_ALL);
    diverges = inf_sign(rest) != 0; /* an inf piece makes the volume inf, pi inf would stay unsolved */
    ast_Cleanup(rest);
    total = ast_MakeBinary(OP_MULT, shells ? ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_PI)) : ast_MakeSymbol(SYM_PI), total);
    setup = ast_Copy(total);
    if(diverges) {
        ast_Cleanup(total);
        total = ast_MakeSymbol(SYM_INF);
    }
    out = applied_integral_answer("V =", total, message);
    if(out != NULL) {
        col = ans_col(0);
        ans_add(col, labelled_ans("set up", value_ans(setup)));
        ans_add(col, out);
    }
    ast_Cleanup(setup);
    ast_Cleanup(total);
    return col;
}

static ans_t *volume_calc(applied_job_t *j) {
    return applied_volume(j->a[0], j->a[1], j->a[2], j->a[3], j->a[4], j->var, j->axis, j->message);
}

static const char *axis_of(char **piece, Symbol var, char *axis) {
    /* axis typed y=3 or x=0, cut at the = */
    *axis = piece[4][0];
    if((*axis != 'X' && *axis != 'Y') || piece[4][1] != '=' || (var != SYM_X && var != SYM_Y))
        return applied_volume_cmd.usage;
    piece[4] += 2;
    return NULL;
}

const applied_cmd_t applied_volume_cmd = { "volume", "volume(f, g, a<=x<=b, y=c|x=c)", 5, 6, LETTER_FULL, true, false, NULL, NULL, axis_of, volume_calc };

#endif
