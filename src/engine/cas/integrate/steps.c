#include "shared.h"

/*from -inf to inf with f defined everywhere: split at 0, each half is a page of its own under the line that splits. false for the rest*/
static bool improper_both(pcas_ast_t *I, steps_t *out) {
    pcas_ast_t *f = ast_ChildGet(I, 0), *x = ast_ChildGet(I, 1), *pa = ast_ChildGet(I, 2), *pb = ast_ChildGet(I, 3);
    pcas_ast_t *zero = ast_MakeInt(0), *I1, *I2, *r1, *r2, *res;
    domain_t d;
    bool ok;
    int head;

    if(inf_sign(pa) >= 0 || inf_sign(pb) <= 0 || x->type != NODE_SYMBOL || zero == NULL || !domain(f, x->op.symbol, &d)) {
        ast_Cleanup(zero);
        return false;
    }
    ok = !d.empty && !d.partial && d.nholes == 0 && d.lower == NULL && d.upper == NULL;
    domain_free(&d);
    I1 = ok ? integ_integral_between(ast_Copy(f), x, pa, zero) : NULL;
    I2 = ok ? integ_integral_between(ast_Copy(f), x, zero, pb) : NULL;
    r1 = I1 != NULL ? integ_improper(I1) : NULL;
    r2 = I2 != NULL ? integ_improper(I2) : NULL;
    res = r1 != NULL && r2 != NULL ? integ_improper(I) : NULL;
    ok = res != NULL && !pcas_cancelled;
    if(ok) {
        steps_rule(steps_expr(out, ast_Copy(I)), "improper, split at 0");
        steps_expr(out, ast_MakeBinary(OP_ADD, ast_Copy(I1), ast_Copy(I2)));
        head = out->n - 1;
        steps_in(out);
        ok = integ_improper_steps(I1, out) && integ_improper_steps(I2, out);
        steps_out(out);
        if(ok) {
            steps_rule(&out->line[head], "each end on its own");
            steps_rule(steps_expr(out, ast_MakeBinary(OP_ADD, ast_Copy(r1), ast_Copy(r2))), "add the halves");
            ok = steps_expr(out, ast_Copy(res)) != NULL && !pcas_cancelled;
        }
        if(ok)
            steps_shown(out);
    }
    ast_Cleanup(zero);
    ast_Cleanup(I1);
    ast_Cleanup(I2);
    ast_Cleanup(r1);
    ast_Cleanup(r2);
    ast_Cleanup(res);
    return ok;
}

/*one bad end (infinite, or a number f isnt defined at), f fine up to it: integral up to t, F(t) - F(a), the limit. two infinite ends go to improper_both. false for a hole inside or both ends bad*/
bool integ_improper_steps(pcas_ast_t *I, steps_t *out) {
    pcas_ast_t *f = ast_ChildGet(I, 0), *x = ast_ChildGet(I, 1), *pa = ast_ChildGet(I, 2), *pb = ast_ChildGet(I, 3);
    pcas_ast_t *t, *J, *F, *Ft, *Fc, *res, *bounded, *diff, *far;
    int lo_inf = inf_sign(pa) != 0, hi_inf = inf_sign(pb) != 0, up, dir = 0, head, i;
    double a = -1e300, b = 1e300, h, v, bad_at = 0;
    domain_t d;
    bool ok;

    if(lo_inf && hi_inf)
        return improper_both(I, out);
    if(x->type != NODE_SYMBOL || (!lo_inf && !approx_double(pa, &a)) || (!hi_inf && !approx_double(pb, &b)))
        return false;
    if(lo_inf || hi_inf) {
        up = hi_inf;
    } else { /*two numbers, the end f isn't defined at is the bad one*/
        bool lo_bad = !number_at(f, x, a, &v), hi_bad = !number_at(f, x, b, &v);

        if(lo_bad == hi_bad)
            return false;
        up = hi_bad;
        dir = up ? -1 : 1;
        bad_at = up ? b : a;
    }
    if(!domain(f, x->op.symbol, &d))
        return false;
    ok = !d.empty && !d.partial && (d.lower == NULL || (approx_double(d.lower, &h) && h <= a + 1e-9)) && (d.upper == NULL || (approx_double(d.upper, &h) && h >= b - 1e-9));
    for(i = 0; ok && i < d.nholes; i++) /*a hole on the way, the integral comes in pieces. one at the bad end is fine*/
        ok = !has_symbol(d.holes[i], SYM_N) && approx_double(d.holes[i], &h) && (h < a - 1e-9 || h > b + 1e-9 || (dir != 0 && fabs(h - bad_at) < 1e-9));
    domain_free(&d);
    if(!ok || (res = integ_improper(I)) == NULL)
        return false;
    far = up ? pb : pa;
    t = ast_MakeSymbol(x->op.symbol == SYM_T ? SYM_U : SYM_T);
    J = integ_integral(ast_Copy(f), x);
    bounded = up ? integ_integral_between(ast_Copy(f), x, pa, t) : integ_integral_between(ast_Copy(f), x, t, pb);
    if(t == NULL || J == NULL || bounded == NULL) { /*oom*/
        ast_Cleanup(res);
        ast_Cleanup(t);
        ast_Cleanup(J);
        ast_Cleanup(bounded);
        return false;
    }
    steps_rule(steps_expr(out, ast_Copy(I)), "improper, a limit at the end");
    steps_expr(out, lim(bounded, t, far, dir));
    ast_Cleanup(bounded);
    head = out->n - 1; /*its rule goes on this line, the working goes under it*/
    steps_in(out);
    F = integ_integral_of(J, out);
    steps_out(out);
    ast_Cleanup(J);
    if(F == NULL || pcas_cancelled || out->n >= STEPS_MAX - 3) {
        ast_Cleanup(F);
        ast_Cleanup(res);
        ast_Cleanup(t);
        return false;
    }
    steps_rule(&out->line[head], up ? "int f dx = F(t) - F(a)" : "int f dx = F(b) - F(t)");
    Ft = ast_Copy(F);
    Fc = ast_Copy(F);
    if(Ft != NULL && Fc != NULL) {
        substitute(Ft, x, t);
        substitute(Fc, x, up ? pa : pb);
    }
    diff = up ? ast_MakeBinary(OP_ADD, Ft, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), Fc)) : ast_MakeBinary(OP_ADD, Fc, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), Ft));
    ast_Cleanup(F);
    steps_expr(out, lim(diff, t, far, dir));
    ast_Cleanup(diff);
    ast_Cleanup(t);
    steps_rule(&out->line[out->n - 1], "the limit at the end");
    if(steps_expr(out, res) == NULL || pcas_cancelled) /*page full, it would end without the answer*/
        return false;
    steps_shown(out);
    return true;
}

bool steps_integral(pcas_ast_t *I, steps_t *out) {
    pcas_ast_t *F, *done;
    int k = ast_ChildLength(I);
    step_t *l;
    bool ok;

    out->n = 0;
    if(ast_ChildGet(I, 1) == NULL) /*oom*/
        return false;
    if(isoptype(I, OP_INTEGRAL) && k == 4 && ast_ChildGet(I, 1)->type == NODE_SYMBOL && !integ_defined_between(I)) { /*improper*/
        ok = integ_improper_steps(I, out);
        if(!ok)
            steps_free(out); /*improper_steps leaves its lines to this*/
        return ok;
    }
    if(!isoptype(I, OP_INTEGRAL) || ast_ChildGet(I, 1)->type != NODE_SYMBOL || (k != 2 && k != 4)
       || (F = integ_integral_of(I, out)) == NULL) {
        steps_free(out);
        return false;
    }
    if(k == 4 && integ_jumps_between(F, ast_ChildGet(I, 1), ast_ChildGet(I, 2), ast_ChildGet(I, 3))) {
        ast_Cleanup(F);
        steps_free(out);
        return false;
    }
    if(k == 4) {
        F = integ_between(I, F, out);
    } else if((done = ast_Copy(F)) != NULL) { /*tidied if that changes it, then + C*/
        simplify(done, SIMP_ALL);
        if(!ast_Compare(done, F))
            steps_expr(out, ast_Copy(done));
        if(out->n > 0)
            steps_rule(&out->line[out->n - 1], "+ C");
        simplify_canonical_form(done, CANONICAL_ALL); /*what the rest of the lines get from steps_shown*/
        if((l = steps_expr(out, ast_MakeBinary(OP_ADD, done, ast_MakeSymbol(SYM_C)))) != NULL)
            l->as_is = true; /*the canonical form puts C first*/
        else {
            ast_Cleanup(F); /*page full, it would end without the answer*/
            F = NULL;
        }
    }
    if(F == NULL || pcas_cancelled) {
        ast_Cleanup(F);
        steps_free(out);
        return false;
    }
    ast_Cleanup(F);
    steps_shown(out);
    return true;
}
