#include "shared.h"

/*p is o^(1/n) from isolate, out gets all n roots of o: r(cos t + isin t), t going round 2pi/n
  at a time. a number below 0 starts pi/n round with r = |o|^(1/n), then they're all cos and sin
  of one angle. false when oom*/
bool solve_nth_roots(pcas_ast_t *p, int n, pcas_ast_t **out) {
    pcas_ast_t *o = ast_Copy(ast_ChildGet(p, 0)), *r, *angle, *sine;
    int k, s;

    if(o == NULL)
        return false;
    ast_Cleanup(p); /*out[0] is where it was*/
    simplify(o, SIMP_ALL);
    fold_number_divs(o); /*-3/2 comes back a/b, then (-3/2)^(1/6) goes complex in every root*/
    s = o->type == NODE_NUMBER && mp_rat_compare_zero(o->op.num) < 0;
    if(s)
        mp_rat_neg(o->op.num, o->op.num);
    r = ast_MakeBinary(OP_POW, o, ast_MakeNumber(num_FromFraction(1, n)));
    for(k = 0; k < n; k++) {
        int t = 2 * k + s;

        if(t > n) /*-pi..pi, cos(3pi/2) never folded*/
            t -= 2 * n;
        angle = ast_MakeBinary(OP_MULT, ast_MakeNumber(num_FromFraction(t < 0 ? -t : t, n)), ast_MakeSymbol(SYM_PI));
        sine = ast_MakeUnary(OP_SIN, ast_Copy(angle)); /*before the cos, an oom there frees angle*/
        if(t < 0) /*cos t - isin t, folding cos(-t) and sin(-t) is ~2.4k work a root*/
            sine = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), sine);
        out[k] = ast_MakeBinary(OP_MULT, ast_Copy(r), ast_MakeBinary(OP_ADD, ast_MakeUnary(OP_COS, angle),
            ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_IMAG), sine)));
        if(out[k] == NULL)
            break;
    }
    ast_Cleanup(r);
    if(k == n)
        return true;
    while(k > 0)
        ast_Cleanup(out[--k]);
    out[0] = NULL; /*p went already, nope in isolate still frees other[0]*/
    return false;
}

/*b is a fraction with an even top and an odd bottom, 2/3 and 4/5 (the 1/q ones and whole numbers have their own)*/
static bool even_fraction_top(pcas_ast_t *b) {
    pcas_ast_t *p = ast_Copy(b);
    bool yes = false;

    if(p != NULL) {
        fold_number_divs(p);
        yes = p->type == NODE_NUMBER && !mp_rat_is_integer(p->op.num) && mp_int_is_even(mp_rat_numer_ref(p->op.num)) && !mp_int_is_even(mp_rat_denom_ref(p->op.num));
    }
    ast_Cleanup(p);
    return yes;
}

/*Fluxion: v is a number side never gives, so asin(x) = 4 has no x (in = child with x). asin atan acsc
  give -pi/2 to pi/2, acos asec acot 0 to pi. atan and acot never reach the ends,
  acsc skips 0 and asec pi/2. 1e-5 of slack, the decimal is a float's worth. all of it holds with
  complex on for a real v too, except e^x = -1 (i pi)*/
static bool past_range(pcas_ast_t *side, pcas_ast_t *in, pcas_ast_t *v, bool complex) {
    OperatorType op = optype(side);
    pcas_ast_t *a = ast_ChildGet(side, 0), *b = ast_ChildGet(side, 1);
    double x, lo, hi, pi = 3.14159265358979;

    switch(op) {
    case OP_SIN_INV: case OP_TAN_INV: case OP_CSC_INV: lo = -pi / 2; break;
    case OP_COS_INV: case OP_COT_INV: case OP_SEC_INV: lo = 0; break;
    case OP_SIN: case OP_COS: /*sin(x) = 3/2 has no real x, even with complex on*/
        return approx_float(v, &x) && (x < -1 - 1e-5 || x > 1 + 1e-5);
    case OP_DIV: /*5/(x + 1) = 0 would have x + 1 = 5/0*/
        return in == b && approx_float(v, &x) && x > -1e-9 && x < 1e-9 && !solve_is_zero(a); /*v can still be 0/(1/2)*/
    case OP_POW: case OP_ROOT: case OP_ABS:
        if(!approx_float(v, &x))
            return false;
        if(op == OP_ABS)
            return x < -1e-5;
        /*a positive number to any power is over 0, e^x = -1 had ln(-1) for an x*/
        if(!complex && op == OP_POW && in == b && ((a->type == NODE_NUMBER && mp_rat_compare_zero(a->op.num) > 0)
           || (a->type == NODE_SYMBOL && (a->op.symbol == SYM_EULER || a->op.symbol == SYM_PI))))
            return x <= 0;
        /*an even root is never under 0, sqrt(x) = -1 came back x = 1. the 1/2 can still be a / here*/
        if(op == OP_POW && in == a) {
            pcas_ast_t *p = ast_Copy(b);
            bool even = false, below = false;

            if(p != NULL) {
                fold_number_divs(p);
                even = p->type == NODE_NUMBER && mp_int_is_even(mp_rat_denom_ref(p->op.num));
                below = approx_float(p, &lo) && lo < 0; /*-1 and -1/2 come in as a number, a product with -1 or a fraction*/
            }
            ast_Cleanup(p);
            if(below && x > -1e-9 && x < 1e-9) /*(x + 1)^(-1/2) = 0 would have x + 1 = 0^-2*/
                return true;
            return (even || even_fraction_top(b)) && x < -1e-5; /*x^(2/3) is a root squared, never under 0*/
        }
        if(op == OP_ROOT && in == b && a->type == NODE_NUMBER && mp_rat_is_integer(a->op.num) && mp_int_is_even(mp_rat_numer_ref(a->op.num)))
            return x < -1e-5;
        return false;
    default: return false;
    }
    if(!approx_float(v, &x))
        return false; /*a letter in it, can't tell*/
    hi = lo + pi;
    if(op == OP_TAN_INV || op == OP_COT_INV)
        return x < lo + 1e-5 || x > hi - 1e-5;
    if((op == OP_SEC_INV || op == OP_CSC_INV) && x > (lo + hi) / 2 - 1e-5 && x < (lo + hi) / 2 + 1e-5)
        return true;
    return x < lo - 1e-5 || x > hi + 1e-5;
}

/*(1/2)pi, what acos(0) comes back as*/
bool is_half_pi(pcas_ast_t *e) {
    mp_small p, q;

    return isoptype(e, OP_MULT) && ast_ChildLength(e) == 2 && fraction_ints(ast_ChildGet(e, 0), &p, &q) && p == 1 && q == 2
           && ast_ChildGet(e, 1)->type == NODE_SYMBOL && ast_ChildGet(e, 1)->op.symbol == SYM_PI;
}

int solve_isolate(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex) {
    pcas_ast_t *side = e, *other[SOLVE_MAX];
    int m = 1, i;
    mp_small n;
    bool family = false;

    other[0] = ast_MakeInt(0);
    while(side->type != NODE_SYMBOL && !pcas_cancelled) {
        pcas_ast_t *a, *b, *in = NULL, *c;
        OperatorType op;
        bool half = false;

        if(side->type != NODE_OPERATOR)
            goto nope;
        op = optype(side);
        a = ast_ChildGet(side, 0);
        b = ast_ChildGet(side, 1);
        for(c = a; c != NULL; c = c->next)
            if(has_symbol(c, var))
                in = c;
        if(in == NULL)
            goto nope;

        { /*Fluxion: past what that layer ever gives, no root there. the app solves with complex on*/
            int k = 0;

            for(i = 0; i < m; i++) {
                if(past_range(side, in, other[i], complex))
                    ast_Cleanup(other[i]);
                else
                    other[k++] = other[i];
            }
            m = k;
        }

        for(i = 0; i < m; i++) {
            pcas_ast_t *o = other[i], *t = NULL;

            switch(op) {
            case OP_ADD:  t = ast_MakeBinary(OP_ADD, o, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), rest_of(side, in, OP_ADD))); break;
            case OP_MULT: t = ast_MakeBinary(OP_DIV, o, rest_of(side, in, OP_MULT)); break;
            case OP_DIV:  t = in == a ? ast_MakeBinary(OP_MULT, o, ast_Copy(b)) : ast_MakeBinary(OP_DIV, ast_Copy(a), o); break;
            case OP_POW:  /*the root of it, or a log of it*/
                t = in == a ? ast_MakeBinary(OP_POW, o, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(b)))
                            : ast_MakeBinary(OP_LOG, ast_Copy(a), o);
                break;
            case OP_ROOT: if(in == b) t = ast_MakeBinary(OP_POW, o, ast_Copy(a)); break;
            case OP_LOG:  if(in == b) t = ast_MakeBinary(OP_POW, ast_Copy(a), o); break;
            case OP_ABS:  t = o; break; /*Fluxion: and -o, after the loop*/
            /*the whole family, not just the principal one. the second one for
              sin and cos gets added after the loop, unless the two are half a
              turn apart (sin = 0, cos = 0), then it's one family every pi*/
            case OP_SIN: case OP_COS: case OP_TAN: case OP_COT: {
                pcas_ast_t *inv = ast_MakeUnary(op == OP_SIN ? OP_SIN_INV : op == OP_COS ? OP_COS_INV : op == OP_COT ? OP_COT_INV : OP_TAN_INV, o);

                if(inv != NULL)
                    simplify(inv, SIMP_ALL);
                if(inv == NULL || pcas_cancelled) { /*Fluxion: oom, o went with inv*/
                    ast_Cleanup(inv);
                    break;
                }
                if(op == OP_SIN && solve_is_zero(inv))
                    half = true;
                if(op == OP_COS && is_half_pi(inv))
                    half = true;
                t = ast_MakeBinary(OP_ADD, inv, turns_of(op == OP_TAN || op == OP_COT || half ? 1 : 2));
                family = true;
                break;
            }
            case OP_SINH: t = ast_MakeUnary(OP_SINH_INV, o); break; /*sinh(x) = 1 is asinh(1)*/
            case OP_COSH: case OP_TANH: { /*cosh over 1 or tanh between -1 and 1, there's none otherwise*/
                double v;

                if(!approx_double(o, &v) || (op == OP_COSH ? v < 1 : fabs(v) >= 1))
                    break;
                t = ast_MakeUnary(op == OP_COSH ? OP_COSH_INV : OP_TANH_INV, o);
                break;
            }
            case OP_SIN_INV: t = ast_MakeUnary(OP_SIN, o); break;
            case OP_COS_INV: t = ast_MakeUnary(OP_COS, o); break;
            case OP_TAN_INV: t = ast_MakeUnary(OP_TAN, o); break;
            case OP_COT_INV: t = ast_MakeUnary(OP_COT, o); break; /*Fluxion*/
            case OP_SEC_INV: t = ast_MakeUnary(OP_SEC, o); break; /*Fluxion*/
            case OP_CSC_INV: t = ast_MakeUnary(OP_CSC, o); break; /*Fluxion*/
            default: break;
            }
            other[i] = t;
            if(t == NULL) {
                if(!pcas_cancelled) /*Fluxion: no rule for it, o's still here. an oom freed it with t*/
                    ast_Cleanup(o);
                goto nope;
            }
        }
        if(op == OP_POW && in == a && whole_number(b, &n)) {
            if(complex && n >= 2) {
                if(m > 1 || n > SOLVE_MAX || !solve_nth_roots(other[0], (int)n, other)) /*m > 1 would be m*n of them, unknown till something needs it*/
                    goto nope;
                m = (int)n;
            } else if(n % 2 == 0) {
                int k = m;

                for(i = 0; i < k && m < SOLVE_MAX; i++)
                    other[m++] = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(other[i]));
            }
        }
        if(op == OP_ABS || op == OP_COSH || (op == OP_POW && in == a && even_fraction_top(b))) { /*Fluxion: abs(u) = o is u = o or u = -o, the one 0 once. cosh the same, x^(2/3) = 4 is 8 and -8*/
            int k = m;

            for(i = 0; i < k && m < SOLVE_MAX; i++)
                if(!solve_is_zero(other[i]))
                    other[m++] = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(other[i]));
        }
        if((op == OP_SIN || op == OP_COS) && !half) {
            /*sin: pi - asin(v), cos: -acos(v), each plus the turns again. the
              asin is the first child of what the switch just built*/
            int k = m;

            for(i = 0; i < k && m < SOLVE_MAX; i++) {
                pcas_ast_t *neg = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(ast_ChildGet(other[i], 0)));

                other[m++] = ast_MakeBinary(OP_ADD, op == OP_SIN ? ast_MakeBinary(OP_ADD, ast_MakeSymbol(SYM_PI), neg) : neg, turns_of(2));
            }
        }
        side = in;
    }
    if(pcas_cancelled)
        goto nope;

    for(i = 0; i < m; i++) {
        /*the works, so asin(1/2) ends up pi/6. tried the light one for the trig
          families, it leaves pi - pi/6 and (pi/3 + 2pi n)/2 alone, so no. the asin in a
          family got its SIMP_ALL up in the switch, the trig / hyperbolic tables have nothing
          left to find (~260 work each solve). complex stays, peeling an i off after makes 1/i*/
        simplify(other[i], family ? SIMP_ALL & ~(SIMP_ID_TRIG | SIMP_ID_HYPERBOLIC) : SIMP_ALL);
        out[i] = other[i];
    }
    return m;

nope:
    for(i = 0; i < m; i++)
        ast_Cleanup(other[i]);
    return SOLVE_UNKNOWN;
}

/*k pi n, the trig families' integer. n is just the letter n, so an equation
  with its own n in it is going to get confusing (the nspire has n1, n2.. todo)*/
pcas_ast_t *turns_of(int k) {
    pcas_ast_t *t = ast_MakeOperator(OP_MULT);

    if(t == NULL)
        return NULL;
    ast_ChildAppend(t, ast_MakeInt(k));
    ast_ChildAppend(t, ast_MakeSymbol(SYM_PI));
    ast_ChildAppend(t, ast_MakeSymbol(SYM_N));
    return t;
}

/*the family with one integer in for n, not simplified. approx_number folds it for the
  range check and keepers get SIMP_ALL. a SIMP_SOLVE first gets SIMP_ALL stuck on
  (-pi)/12+1/2+pi/2 instead of 1/2+(5pi)/12. NULL when oom*/
pcas_ast_t *solve_at_n(pcas_ast_t *root, pcas_ast_t *sym, int k) {
    pcas_ast_t *c = ast_Copy(root), *v = ast_MakeInt(k);

    if(c == NULL || v == NULL) {
        ast_Cleanup(c);
        ast_Cleanup(v);
        return NULL;
    }
    substitute(c, sym, v);
    ast_Cleanup(v);
    return c;
}
