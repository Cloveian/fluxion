#include "shared.h"

/*Fluxion: X^n as (X, n) for a whole number n, anything else as (it, 1)*/
static pcas_ast_t *power_base(pcas_ast_t *e, mp_small *n) {
    mp_small den;

    if(isoptype(e, OP_POW) && ast_ChildGet(e, 1) != NULL && ast_ChildGet(e, 1)->type == NODE_NUMBER
       && mp_rat_to_ints(ast_ChildGet(e, 1)->op.num, n, &den) == MP_OK && den == 1 && *n > 0)
        return ast_ChildGet(e, 0);
    *n = 1;
    return e;
}

/*Fluxion: f becomes base^n (1 if n is 0)*/
static void set_power(pcas_ast_t *f, pcas_ast_t *base, mp_small n) {
    pcas_ast_t *b = ast_Copy(base);

    replace_node(f, n == 0 ? ast_MakeNumber(num_FromInt(1)) : factor_power_or_self(b, (int)n));
    if(n == 0)
        ast_Cleanup(b);
}

static pcas_ast_t *as_product(pcas_ast_t *e) {
    if(e == NULL || isoptype(e, OP_MULT))
        return e;
    return ast_MakeUnary(OP_MULT, e);
}

/*Fluxion: a top or bottom as a product cancel can use. one letter, the patterns, what every term shares and then those, or two pairs*/
static void cancel_factor(pcas_ast_t *e) {
    pcas_ast_t *f;

    if(pcas_cancelled)
        return;

    /*a power's base and a product's factors one at a time, (A^2_B^2)^2 and 2(A^2_B^2). the power goes over the factors after*/
    if(isoptype(e, OP_POW)) {
        cancel_factor(ast_ChildGet(e, 0));
        expand(e, EXP_DISTRIB_POWERS);
        simplify(e, SIMP_COMMUTATIVE);
        return;
    }
    if(isoptype(e, OP_MULT)) {
        for(f = ast_ChildGet(e, 0); f != NULL; f = f->next)
            cancel_factor(f);
        simplify(e, SIMP_COMMUTATIVE);
        return;
    }

    if(factor_factor_polynomial(e) || factor_factor_patterns(e) || !isoptype(e, OP_ADD))
        return;
    /*the pieces can still factor, W(X^2_1)(Y+Z). both leave a product so this only walks the pieces*/
    if(factor_take_common(e) || factor_take_pairs(e))
        cancel_factor(e);
}

/*Fluxion: a and b are sums with a+b = 0, X_Y and Y_X*/
bool factor_opposite(pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *sum;
    bool zero;

    if(!isoptype(a, OP_ADD) || !isoptype(b, OP_ADD) || ast_ChildLength(a) != ast_ChildLength(b))
        return false;
    sum = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_Copy(b));
    simplify(sum, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
    zero = sum != NULL && is_ast_int(sum, 0); /*oom*/
    ast_Cleanup(sum);
    return zero;
}

/*Fluxion: one fraction: factor the top and bottom, take out what they share. finally works*/
static bool cancel_fraction(pcas_ast_t *e) {
    pcas_ast_t *num = ast_Copy(ast_ChildGet(e, 0)), *den = ast_Copy(ast_ChildGet(e, 1));
    pcas_ast_t *df, *nf, *whole;
    bool changed = false, negative = false;

    /*same shape as factor_polynomial()'s factors, so they compare: X_3 parses as X+-1*3*/
    simplify(num, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
    simplify(den, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
    if(pcas_cancelled)
        goto out;

    /*0/(1_X) is just 0, from comdenom(1/(X_1)+1/(1_X))*/
    if(is_ast_int(num, 0) && !is_ast_int(den, 0)) {
        ast_Cleanup(den);
        replace_node(e, num);
        return true;
    }

    cancel_factor(num);
    cancel_factor(den);

    /*a bottom inside goes over to the other side, ((X^2_1)/(X+3))/((X_1)/(X+3)). (X^2/2_1/2) only turns into one after factoring*/
    whole = ast_MakeBinary(OP_DIV, num, den);
    while(!pcas_check() && simplify_rational(whole)); /*one pass can leave A/(B(C/D))*/
    num = ast_ChildRemoveIndex(whole, 0);
    den = ast_ChildRemoveIndex(whole, 0);
    ast_Cleanup(whole);
    simplify(num, SIMP_COMMUTATIVE);
    simplify(den, SIMP_COMMUTATIVE);

    num = as_product(num);
    den = as_product(den);
    if(pcas_cancelled)
        goto out;

    for(df = ast_ChildGet(den, 0); df != NULL; df = df->next) {
        mp_small nd, nn;
        pcas_ast_t *bd = power_base(df, &nd);

        if(bd->type == NODE_NUMBER || isoptype(bd, OP_DIV))
            continue;

        for(nf = ast_ChildGet(num, 0); nf != NULL; nf = nf->next) {
            pcas_ast_t *bn = power_base(nf, &nn);

            bool flip = !ast_Compare(bn, bd) && factor_opposite(bn, bd);

            if(flip || ast_Compare(bn, bd)) {
                mp_small k = nn < nd ? nn : nd;

                /*bd goes away with df, so copy it first*/
                pcas_ast_t *base = ast_Copy(bd);

                set_power(nf, bn, nn - k); /*its own base, bd is its negative on a flip*/
                set_power(df, base, nd - k);
                ast_Cleanup(base);
                negative ^= flip && k % 2 == 1;
                changed = true;
                break;
            }
        }
    }

    if(changed) {
        if(negative)
            num = ast_MakeBinary(OP_MULT, ast_MakeNumber(num_FromInt(-1)), num);
        replace_node(ast_ChildGet(e, 0), num);
        replace_node(ast_ChildGet(e, 1), den);
        simplify(e, SIMP_COMMUTATIVE | SIMP_EVAL);
        return true;
    }

out: /*num or den can be NULL after an oom*/
    ast_Cleanup(num);
    ast_Cleanup(den);
    return false;
}

bool cancel_fractions(pcas_ast_t *e) {
    pcas_ast_t *child;
    bool changed = false;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(e->type != NODE_OPERATOR)
        return false;

    for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
        changed |= cancel_fractions(child);

    if(isoptype(e, OP_DIV))
        changed |= cancel_fraction(e);
    return changed;
}

/*Fluxion: the factor in prod with f's base (the number, if f is one), or NULL*/
/*number? i hardly know 'er bwaahaweha*/
/*he..he...*/
static pcas_ast_t *find_factor(pcas_ast_t *prod, pcas_ast_t *f) {
    mp_small n;
    pcas_ast_t *g, *b = power_base(f, &n);

    for(g = ast_ChildGet(prod, 0); g != NULL; g = g->next) {
        if(f->type == NODE_NUMBER || g->type == NODE_NUMBER ? f->type == g->type : ast_Compare(power_base(g, &n), b))
            return g; /*a number's power never takes a plain number, lcm_merge would turn it into the power*/
    }
    return NULL;
}

/*Fluxion: a term's denominator as a product of factors, NULL if it has none*/
static pcas_ast_t *term_den(pcas_ast_t *t) {
    pcas_ast_t *den, *f;
    mp_small n;

    if(!isoptype(t, OP_DIV))
        return NULL;
    den = ast_Copy(ast_ChildGet(t, 1));
    simplify(den, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
    factor_factor_polynomial(den);
    den = as_product(den);

    /*factoring hands back 20000^2 and eval leaves it. folded and multiplied into the one
      number, two numbers in a bottom got *dih*vided out of the one number in the lcm twice*/
    for(f = ast_ChildGet(den, 0); f != NULL; f = f->next) {
        pcas_ast_t *b = power_base(f, &n);

        if(b != f && b->type == NODE_NUMBER && mp_rat_is_integer(b->op.num) && n <= 64) {
            mp_rat r = num_FromInt(1);

            if(r != NULL && mp_int_expt(mp_rat_numer_ref(b->op.num), n, mp_rat_numer_ref(r)) == MP_OK)
                replace_node(f, ast_MakeNumber(r));
            else if(r != NULL) /*Fluxion: oom*/
                num_Cleanup(r);
        }
    }
    simplify(den, SIMP_COMMUTATIVE | SIMP_EVAL);
    return as_product(den);
}

/*Fluxion: lcm takes in den: each base at the larger power, the numbers' lcm*/
/*UwU*/
static void lcm_merge(pcas_ast_t *lcm, pcas_ast_t *den) {
    pcas_ast_t *f;

    for(f = ast_ChildGet(den, 0); f != NULL; f = f->next) {
        pcas_ast_t *g = find_factor(lcm, f);
        mp_small nf, ng;

        if(g == NULL) {
            ast_ChildAppend(lcm, ast_Copy(f));
        } else if(f->type == NODE_NUMBER) {
            mp_int_lcm(mp_rat_numer_ref(g->op.num), mp_rat_numer_ref(f->op.num), mp_rat_numer_ref(g->op.num));
        } else {
            pcas_ast_t *base = ast_Copy(power_base(f, &nf));

            power_base(g, &ng);
            if(nf > ng)
                set_power(g, base, nf);
            ast_Cleanup(base);
        }
    }
}

/*Fluxion: mult (a copy of the lcm) becomes lcm / den. every factor of den is in it*/
static void lcm_divide(pcas_ast_t *mult, pcas_ast_t *den) {
    pcas_ast_t *f;

    for(f = ast_ChildGet(den, 0); f != NULL; f = f->next) {
        pcas_ast_t *g = find_factor(mult, f);
        mp_small nf, ng;

        if(g == NULL) /*oom*/
            return;
        if(f->type == NODE_NUMBER) {
            mp_int_div(mp_rat_numer_ref(g->op.num), mp_rat_numer_ref(f->op.num), mp_rat_numer_ref(g->op.num), NULL);
        } else {
            pcas_ast_t *base = ast_Copy(power_base(f, &nf));

            power_base(g, &ng);
            set_power(g, base, ng - nf);
            ast_Cleanup(base);
        }
    }
}

/*Fluxion: one sum with fractions in it becomes one fraction*/
static void comdenom_sum(pcas_ast_t *e, bool factored) {
    pcas_ast_t *t, *den, *num, *lcm = ast_MakeOperator(OP_MULT), *frac;

    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next) {
        if((den = term_den(t)) != NULL) {
            lcm_merge(lcm, den);
            ast_Cleanup(den);
        }
    }

    /*each term's top times what its bottom is missing from the lcm*/
    num = ast_MakeOperator(OP_ADD);
    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next) {
        pcas_ast_t *mult = ast_Copy(lcm);

        if((den = term_den(t)) != NULL) {
            lcm_divide(mult, den);
            ast_Cleanup(den);
            ast_ChildAppend(mult, ast_Copy(ast_ChildGet(t, 0)));
        } else {
            ast_ChildAppend(mult, ast_Copy(t));
        }
        ast_ChildAppend(num, mult);
    }

    expand(num, EXP_ALL);
    simplify(num, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
    simplify(lcm, SIMP_COMMUTATIVE | SIMP_EVAL);

    frac = ast_MakeBinary(OP_DIV, num, lcm);
    if(frac == NULL) /*oom, it freed num and lcm*/
        return;
    cancel_fraction(frac);
    if(!isoptype(frac, OP_DIV)) { /*Fluxion: it all cancelled, x/(x-1)-1/(x-1) is just 1. was a NULL deref*/
        replace_node(e, frac);
        return;
    }
    num = ast_ChildGet(frac, 0);
    den = ast_ChildGet(frac, 1);

    /*like the nspire: comDenom expands the top and bottom, factor factors them*/
    if(factored) {
        factor(num, FAC_ALL);
        simplify(num, SIMP_COMMUTATIVE | SIMP_EVAL);
    } else {
        expand(num, EXP_ALL);
        simplify(num, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_EVAL | SIMP_LIKE_TERMS);
        expand(den, EXP_ALL);
        simplify(den, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_EVAL | SIMP_LIKE_TERMS);
    }
    replace_node(e, frac);
}

bool comdenom(pcas_ast_t *e, bool factored) {
    pcas_ast_t *child;
    bool changed = false;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(e->type != NODE_OPERATOR)
        return false;

    /*inner sums first, so a sum sees its fractions as fractions*/
    for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
        changed |= comdenom(child, factored);

    if(isoptype(e, OP_ADD)) {
        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next) {
            pcas_ast_t *split = ast_SplitFraction(child); /*1/4 is a 1 over a 4 here*/

            if(split != NULL)
                replace_node(child, split);
            else
                fractions_to_bars(child); /*and (1/4)x is x over 4*/
        }
        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next) {
            if(isoptype(child, OP_DIV)) {
                comdenom_sum(e, factored);
                changed = true;
                break;
            }
        }
    }

    /*Fluxion: sqrt(2(D_C)/A) stays whole, the top of that fraction is factored here*/
    if(factored && isoptype(e, OP_POW) && isoptype(ast_ChildGet(e, 0), OP_DIV)) {
        child = ast_ChildGet(ast_ChildGet(e, 0), 0);
        factor(child, FAC_ALL);
        simplify(child, SIMP_COMMUTATIVE | SIMP_EVAL);
        changed = true;
    }

    /*X(Y+1/Y) is now X((Y^2+1)/Y): one fraction*/
    if(changed)
        simplify(e, SIMP_COMMUTATIVE | SIMP_RATIONAL);
    return changed;
}
