#include "shared.h"

/*Fluxion: limits, worked out the way you would on paper. not in upstream PineappleCAS.*/

/*from one side, dir 1 the right and -1 the left: f(a + dir/x) as x -> inf. e^(1/x) at 0 is inf from the right, 0 from the left*/
static pcas_ast_t *one_side(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, bool root) {
    pcas_ast_t *g = ast_Copy(f), *to, *out = NULL;

    to = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_DIV, ast_MakeInt(dir), ast_Copy(var)));
    if(g != NULL && to != NULL && substitute(g, var, to)) {
        simplify(g, SIMP_ALL); /*1/(1/x) is x, limit_far only does the light one*/
        out = limit_limit_far(g, var, 1, root);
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
    s = d != NULL ? limit_sign_of(d) : 2;
    ast_Cleanup(d);
    return s == 1 || s == -1;
}

/*left side as the right side of f(2a-x), for (x+sin(x))/(x-sin(x)) at 0 where far only sees the right one. new, NULL if none*/
static pcas_ast_t *mirrored_side(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, bool root) {
    pcas_ast_t *g = ast_Copy(f), *to = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(a)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(var))), *out = NULL;

    if(g != NULL && to != NULL && substitute(g, var, to)) {
        simplify(g, SIMP_ALL);
        out = one_side(g, var, a, 1, root);
    }
    ast_Cleanup(g);
    ast_Cleanup(to);
    return out;
}

/*when the usual way finds nothing: the side asked for, or both sides when they agree (1/x^2 at 0), dne when they don't. l the line to put the rule on*/
static pcas_ast_t *sides(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, bool root, steps_t *s, step_t *l) {
    pcas_ast_t *r, *left = NULL;

    if(pcas_cancelled || (r = one_side(f, var, a, dir != 0 ? dir : 1, root)) == NULL)
        return NULL;
    if(dir == 0 && (left = mirrored_side(f, var, a, root)) == NULL)
        left = one_side(f, var, a, -1, root);
    if(dir == 0 && (left == NULL || !ast_Compare(r, left))) {
        if(left != NULL && root && ends_differ(r, left)) { /*not when it's a piece of something bigger, a dne can't go in a sum*/
            l = limit_step(s, l, "x -> a+", r);
            l = limit_step(s, l, "x -> a-", left);
            r = ast_MakeSymbol(SYM_DNE);
            limit_step(s, l, "L- != L+", ast_Copy(r));
            return r;
        }
        ast_Cleanup(r);
        ast_Cleanup(left);
        return NULL;
    }
    ast_Cleanup(left);
    limit_step(s, l, dir > 0 ? "x -> a+" : dir < 0 ? "x -> a-" : "x -> a", ast_Copy(r));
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
        lt = t != NULL && !pcas_cancelled ? limit_limit_of(t, var, a, NULL, false, dir) : NULL; /*oom leaves t short a child*/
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
        n = limit_step(s, l, "lim (u + v) = lim u + lim v", terms);
        *last = limit_step(s, n, "lim u = U, lim v = V", ast_Copy(total));
    }
    simplify(total, SIMP_ALL);
    return total;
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
    if(!isoptype(e, OP_LOG) || ast_ChildGet(e, 1) == NULL || !isoptype(ast_ChildGet(e, 1), OP_ADD) || ast_ChildLength(ast_ChildGet(e, 1)) != 2) /*a LOG with one child is oom*/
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
    out = limit_limit_of(g, var, a, NULL, false, dir);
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
    L = limit_limit_of(g, var, a, NULL, false, dir);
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
pcas_ast_t *limit_limit_of(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, steps_t *s, bool root, int dir) {
    pcas_ast_t *g, *top, *bottom, *t, *b, *out = NULL;
    step_t *l = NULL, *end;
    bool cancelled, tan;
    double pole_at;
    int tries;

    if(s != NULL && (t = lim(f, var, a, dir)) != NULL) {
        simplify(ast_ChildGet(t, 0), SIMP_LIGHT); /*x^2_1 parses as x^2+-1*1, it showed a lone minus*/
        l = steps_expr(s, t);
    }
    end = l;
    if(inf_sign(a) != 0) {
        out = limit_limit_far(f, var, inf_sign(a), root);
        if(out != NULL) {
            step_t *before = l;
            const char *last = "1/x -> 0";

            l = limit_over_power(s, l, f, var, a);
            if(l == before)
                l = limit_conjugate_steps(s, l, f, var, a);
            if(l == before) {
                l = limit_inf_lhopital(s, l, f, var, a);
                if(l != before)
                    last = "x = inf";
            }
            limit_step(s, l, l != before ? last : "x = inf", ast_Copy(out));
        } else if(!pcas_cancelled && (out = limit_squeezed(f, var, a, dir, s, l, &end)) != NULL) {
            limit_step(s, end, "g <= f <= h, lim g = lim h = L", ast_Copy(out));
        } else if(!pcas_cancelled && (out = sum_of_limits(f, var, a, dir, s, l, &end)) != NULL) {
            limit_step(s, end, NULL, ast_Copy(out));
        } else if(root && !pcas_cancelled && limit_keeps_going_round(f, var)) {
            out = ast_MakeSymbol(SYM_DNE);
            end = limit_round_lines(s, l, f, var);
            limit_step(s, end != NULL ? end : l, end != NULL ? "L1 != L2" : "-1 <= sin x <= 1", ast_Copy(out));
        } else if(!pcas_cancelled && (has_operator(f, OP_SINH) || has_operator(f, OP_COSH) || has_operator(f, OP_TANH)) && (g = ast_Copy(f)) != NULL) {
            hyper_to_exp(g); /*sinh(x)/e^x*/
            simplify(g, SIMP_LIGHT);
            steps_rule(l, "sinh x = (e^x - e^(-x))/2");
            out = limit_limit_of(g, var, a, s, root, dir);
            ast_Cleanup(g);
        } else if(!pcas_cancelled && inf_sign(a) > 0 && (g = ast_Copy(f)) != NULL) {
            if(dominant_logs(g, var)) { /*ln(2^x + 3^x) is x ln(3) + ln(1 + (2/3)^x)*/
                simplify(g, SIMP_ALL);
                out = limit_limit_of(g, var, a, s, root, dir);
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
        limit_step(s, l, "floor, ceil and sign are constant on each side", ast_Copy(out));
        return out;
    }
    if((out = limit_squeezed(f, var, a, dir, s, l, &end)) != NULL) {
        limit_step(s, end, "g <= f <= h, lim g = lim h = L", ast_Copy(out));
        return out;
    }
    if(root && !pcas_cancelled && approx_double(a, &pole_at) && limit_pole_goes_round(f, var, pole_at, dir)) { /*sin(1/x) at 0*/
        out = ast_MakeSymbol(SYM_DNE);
        limit_step(s, l, "-1 <= sin x <= 1, it keeps going round", ast_Copy(out));
        return out;
    }
    tan = has_operator(f, OP_TAN) && !limit_defined_at(f, var, a);
    if((g = ast_Copy(f)) != NULL && to_sincos(g, tan) && !pcas_cancelled) { /*cancelled leaves it unchagned, it'd go round forever*/
        if(tan)
            steps_rule(l, "tan x = sin(x)/cos(x)");
        if(has_operator(f, OP_SEC))
            steps_rule(l, "sec x = 1/cos(x)");
        if(has_operator(f, OP_CSC))
            steps_rule(l, "csc x = 1/sin(x)");
        if(has_operator(f, OP_COT))
            steps_rule(l, "cot x = cos(x)/sin(x)"); /*the recursion starts its own line*/
        out = limit_limit_of(g, var, a, s, root, dir);
        ast_Cleanup(g);
        return out;
    }
    ast_Cleanup(g);
    if(dir != 0 && (g = ast_Copy(f)) != NULL) { /*abs(x-3) from the right is x-3*/
        if(limit_drop_abs(g, var, a, dir) > 0) {
            steps_rule(l, dir > 0 ? "|x| = x for x > 0" : "|x| = -x for x < 0");
            out = limit_limit_of(g, var, a, s, root, dir);
            ast_Cleanup(g);
            return out;
        }
        ast_Cleanup(g);
    }
    g = ast_Copy(f);
    if(dir != 0 && !limit_real_beside(f, var, a, dir)) {  /*sqrt(x) at 0 from the left*/
        ast_Cleanup(g);
        return NULL;
    }
    if(limit_defined_at(f, var, a)) {
        ast_Cleanup(g);
        return limit_plug_in(s, l, f, var, a, limit_value_at(f, var, a));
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
        l = limit_step(s, l, "a/b + c/d = (ad + bc)/(bd)",lim(g, var, a, dir));
    top = ast_Copy(ast_ChildGet(g, 0));
    bottom = ast_Copy(ast_ChildGet(g, 1));
    ast_Cleanup(g);

    for(tries = 0; tries < TRIES_MAX && !pcas_cancelled; tries++) {
        if(!limit_defined_at(bottom, var, a)) /*x e^(1/x) over 1, no limit to find this way*/
            break;
        if(limit_defined_at(top, var, a)) {
            t = limit_value_at(top, var, a);
        } else { /*ln(sin(x)/x) over x^2, a 0 from its own limit is what l'hopital needs*/
            t = tries < 3 ? limit_limit_of(top, var, a, NULL, false, dir) : NULL;
            if(t != NULL && !is_ast_int(t, 0)) {
                ast_Cleanup(t);
                t = NULL;
            }
        }
        b = limit_value_at(bottom, var, a);
        if(t == NULL || b == NULL) {
            ast_Cleanup(t);
            ast_Cleanup(b);
            break;
        }

        if(!is_ast_int(b, 0)) {
            out = ast_MakeBinary(OP_DIV, t, b);
            simplify(out, SIMP_ALL);
            g = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom));
            limit_plug_in(s, l, g, var, a, out);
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

            ast_Cleanup(limit_plug_in(s, l, g, var, a, zero));
            l = &s->line[s->n - 1];
            factor(ft, FAC_POLYNOMIAL);
            factor(fb, FAC_POLYNOMIAL);
            if(!steps_same(ft, top) || !steps_same(fb, bottom)) {
                fg = ast_MakeBinary(OP_DIV, ft, fb);
                steps_rule(l, "p(x) = (x - r) q(x)");
                l = limit_step(s, l, NULL, lim(fg, var, a, dir));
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
            l = limit_step(s, l, "(u v)/(u w) = v/w", lim(g, var, a, dir));
            out = limit_defined_at(g, var, a) ? limit_plug_in(s, l, g, var, a, limit_value_at(g, var, a)) : NULL;
            ast_Cleanup(g);
            break;
        }
        if(cancelled) {
            ast_Cleanup(top);
            ast_Cleanup(bottom);
            top = ast_Copy(ast_ChildGet(g, 0));
            bottom = ast_Copy(ast_ChildGet(g, 1));
            l = limit_step(s, l, "(u v)/(u w) = v/w", lim(g, var, a, dir));
        } else {
            t = slope_of(top, var);
            b = slope_of(bottom, var);
            ast_Cleanup(top);
            ast_Cleanup(bottom);
            top = t;
            bottom = b;
            ast_Cleanup(g);
            g = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom));
            l = limit_step(s, l, "lim f/g = lim f'/g'",lim(g, var, a, dir));
            if(g != NULL && (!limit_defined_at(top, var, a) || !limit_defined_at(bottom, var, a))) { /*(cos(x)/sin(x) - 1/x)/(2x) over one bar, like at the start*/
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
pcas_ast_t *limit_real_limit(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, steps_t *s, bool root, int dir) {
    pcas_ast_t *out = limit_limit_of(f, var, a, s, root, dir);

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

    out = limit_real_limit(ast_ChildGet(e, 0), ast_ChildGet(e, 1), ast_ChildGet(e, 2), NULL, root, limit_side(e));
    if(out == NULL)
        return changed;
    replace_node(e, out);
    return true;
}

bool eval_limit_nodes(pcas_ast_t *e) {
    return limits(e, true);
}
