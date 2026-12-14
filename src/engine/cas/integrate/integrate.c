/*Fluxion: integrals, the way you would do them on paper. not in upstream PineappleCAS.*/

#include "shared.h"

bool integ_trig_first;

/*e becomes the integrals of the terms of g multiplied out. g taken*/
void integ_split_terms(pcas_ast_t *e, pcas_ast_t *g, pcas_ast_t *x) {
    if(g == NULL) /*oom upstream*/
        return;
    expand(g, EXP_ALL);
    simplify(g, SIMP_LIGHT);
    if(isoptype(g, OP_ADD)) { /*a term each, the like terms pass would factor 1/4+cos/2+cos^2/4 back into a square*/
        pcas_ast_t *sum = ast_MakeOperator(OP_ADD), *t;

        for(t = ast_ChildGet(g, 0); t != NULL && sum != NULL; t = t->next)
            ast_ChildAppend(sum, integ_integral(ast_Copy(t), x));
        ast_Cleanup(g);
        g = sum;
        replace_node(e, g);
    } else {
        replace_node(e, integ_integral(g, x));
    }
}

/*(sin(x)+cos(x))/e^x as a term over the bottom each, only when every one comes out. the integrals side by side get put back over one bottom and it loops*/
static const char *split_numerator(pcas_ast_t *e) {
    static int depth;
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *sum, *t, *I, *v;
    bool all;

    if(depth > 0 || !isoptype(f, OP_DIV) || !isoptype(ast_ChildGet(f, 0), OP_ADD) || !has_symbol(ast_ChildGet(f, 1), x->op.symbol))
        return NULL;
    sum = ast_MakeOperator(OP_ADD);
    all = sum != NULL;
    depth++;
    for(t = ast_ChildGet(ast_ChildGet(f, 0), 0); t != NULL && all && !pcas_cancelled; t = t->next) {
        I = integ_integral(ast_MakeBinary(OP_DIV, ast_Copy(t), ast_Copy(ast_ChildGet(f, 1))), x);
        v = I != NULL ? integ_integral_of(I, NULL) : NULL;
        ast_Cleanup(I);
        all = v != NULL;
        if(all)
            ast_ChildAppend(sum, v);
    }
    depth--;
    if(all && !pcas_cancelled) {
        replace_node(e, sum);
        return "(a + b)/c = a/c + b/c";
    }
    ast_Cleanup(sum);
    return NULL;
}

/*one rule on the integral node e, in place. its name, NULL when nothing fits*/
static const char *one_rule(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *n, *c, *rest;
    const char *name;


    if(!has_symbol(f, x->op.symbol)) { /*3 is 3x*/
        replace_node(e, ast_MakeBinary(OP_MULT, ast_Copy(f), ast_Copy(x)));
        return "int c dx = cx";
    }
    if(isoptype(f, OP_ADD)) {
        n = ast_MakeOperator(OP_ADD);
        for(c = ast_ChildGet(f, 0); c != NULL && n != NULL; c = c->next)
            ast_ChildAppend(n, integ_integral(ast_Copy(c), x));
        replace_node(e, n);
        return "int (u + v) dx = int u dx + int v dx";
    }
    if(isoptype(f, OP_MULT) && (c = integ_constant_part(f, x, &rest)) != NULL) {
        replace_node(e, ast_MakeBinary(OP_MULT, c, integ_integral(rest, x)));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_DIV) && !has_symbol(ast_ChildGet(f, 1), x->op.symbol)) { /*x^2/2*/
        replace_node(e, ast_MakeBinary(OP_DIV, integ_integral(ast_Copy(ast_ChildGet(f, 0)), x), ast_Copy(ast_ChildGet(f, 1))));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_DIV) && !has_symbol(ast_ChildGet(f, 0), x->op.symbol) && !is_ast_int(ast_ChildGet(f, 0), 1)) { /*3/x*/
        replace_node(e, ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)),
            integ_integral(ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(f, 1))), x)));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_DIV) && isoptype(ast_ChildGet(f, 1), OP_MULT) && (c = integ_constant_part(ast_ChildGet(f, 1), x, &rest)) != NULL) { /*1/(2e^(2x))*/
        replace_node(e, ast_MakeBinary(OP_DIV, integ_integral(ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(f, 0)), rest), x), c));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_DIV) && isoptype(ast_ChildGet(f, 0), OP_MULT) && (c = integ_constant_part(ast_ChildGet(f, 0), x, &rest)) != NULL) { /*2sin(2x)/e^x*/
        replace_node(e, ast_MakeBinary(OP_MULT, c, integ_integral(ast_MakeBinary(OP_DIV, rest, ast_Copy(ast_ChildGet(f, 1))), x)));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_ABS) && isoptype(ast_ChildGet(f, 0), OP_POW) && ast_ChildGet(ast_ChildGet(f, 0), 1)->type == NODE_NUMBER) { /*|x^5|*/
        c = ast_ChildGet(f, 0);
        replace_node(e, integ_integral(ast_MakeBinary(OP_POW, ast_MakeUnary(OP_ABS, ast_Copy(ast_ChildGet(c, 0))), ast_Copy(ast_ChildGet(c, 1))), x));
        return "|u^n| = |u|^n";
    }
    if((name = integ_table(f, x, &n)) != NULL) {
        replace_node(e, n);
        return name;
    }
    if((name = integ_reciprocal_trig(e)) != NULL)
        return name;
    if((name = integ_trig_power(e)) != NULL)
        return name;
    if((name = integ_trig_reduce(e)) != NULL)
        return name;
    if((name = integ_trig_product(e)) != NULL)
        return name;
    if((name = integ_exp_trig_pow(e)) != NULL)
        return name;
    if((name = integ_product_to_sum(e)) != NULL)
        return name;
    if((name = integ_one_plus_trig(e)) != NULL)
        return name;
    if((name = integ_half_angle_root(e)) != NULL)
        return name;
    if((name = integ_pyth_rule(e)) != NULL)
        return name;
    if(integ_trig_first) {
        if((name = integ_shift_square(e, subs)) != NULL)
            return name;
        if((name = integ_trig_sub(e, subs)) != NULL)
            return name;
    }
    if((name = integ_abs_times_poly(e)) != NULL)
        return name;
    if(isoptype(f, OP_POW) && isoptype(ast_ChildGet(f, 0), OP_ADD) && integ_has_e_power(ast_ChildGet(f, 0)) && (name = integ_multiply_out(e)) != NULL)
        return name; /*(e^x+e^-x)^3, the substitution u = e^x doesn't get anywhere with an odd power*/
    if((name = integ_exp_pole(e)) != NULL)
        return name;
    if((name = integ_usub(e, subs)) != NULL)
        return name;
    if((name = integ_multiply_out(e)) != NULL)
        return name;
    if((name = integ_sin_cos_form(e)) != NULL)
        return name;
    if((name = integ_double_angle(e)) != NULL)
        return name;
    if((name = integ_sin_cos_pair(e)) != NULL)
        return name;
    if((name = integ_shift_square(e, subs)) != NULL)
        return name;
    if((name = integ_trig_sub(e, subs)) != NULL)
        return name;
    if((name = integ_exp_trig(e)) != NULL)
        return name;
    if((name = integ_fraction_bottom(e)) != NULL)
        return name;
    if((name = integ_letter_linear_bottom(e)) != NULL)
        return name;
    if((name = integ_letter_linear_power(e)) != NULL)
        return name;
    if((name = integ_long_division(e)) != NULL)
        return name;
    if((name = integ_quad_over_quad(e)) != NULL)
        return name;
    if((name = integ_quadratic_squared(e)) != NULL)
        return name;
    if((name = integ_squared_split(e)) != NULL)
        return name;
    if((name = integ_partial_fractions(e)) != NULL)
        return name;
    if((name = integ_letter_roots(e)) != NULL)
        return name;
    if((name = integ_quadratic_bottom(e)) != NULL)
        return name;
    if((name = integ_quartic_one(e)) != NULL)
        return name;
    if((name = integ_biquadratic(e)) != NULL)
        return name;
    if((name = integ_cyclotomic(e)) != NULL)
        return name;
    if((name = integ_cyclotomic_minus(e, subs)) != NULL)
        return name;
    if((name = integ_quartic_over_five(e, subs)) != NULL)
        return name;
    if((name = integ_scale_binomial(e, subs)) != NULL)
        return name;
    if((name = integ_quadratic_power(e)) != NULL)
        return name;
    if((name = integ_reduction(e)) != NULL)
        return name;
    if((integ_has_e_power(f) || has_operator(f, OP_SIN) || has_operator(f, OP_COS)) && (name = integ_hyperbolic_form(e)) != NULL) /*e^x sinh(2x) and sinh(x) cos(x) go round in circles by parts*/
        return name;
    if((name = integ_multiple_angle(e)) != NULL)
        return name;
    if((name = integ_reciprocal_pair(e)) != NULL)
        return name;
    if((name = integ_by_parts(e, subs)) != NULL)
        return name;
    if((name = integ_hyperbolic_form(e)) != NULL)
        return name;
    if((name = integ_tangent_sub(e, subs, false)) != NULL)
        return name;
    if((name = integ_tangent_sub(e, subs, true)) != NULL)
        return name;
    if(isoptype(f, OP_DIV) && integ_liate(ast_ChildGet(f, 1), x) == 1 && isoptype(ast_ChildGet(f, 1), OP_POW)) { /*X/e^(2X) is X e^(-2X), simplify wrote it the first way*/
        pcas_ast_t *bottom = ast_ChildGet(f, 1), *as = ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)),
            ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(bottom, 0)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(ast_ChildGet(bottom, 1)))));

        simplify(as, SIMP_NORMALIZE | SIMP_COMMUTATIVE); /*not eval, that writes the -2X back as a bottom*/
        n = integ_integral(as, x);
        if(n != NULL && (name = integ_by_parts(n, subs)) != NULL) {
            replace_node(e, n);
            return name;
        }
        ast_Cleanup(n);
    }
    return split_numerator(e);
}

/*a = b, c = d on one line, all four taken*/
void integ_eq_pair(steps_t *s, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *c, pcas_ast_t *d) {
    step_t *l = steps_eq(s, a, b);

    if(l == NULL) {
        ast_Cleanup(c);
        ast_Cleanup(d);
        return;
    }
    l->list = l->as_is = true;
    l->eq[1].left = c;
    l->eq[1].right = d;
    l->eqs = 2;
}

/*a fraction or a non-whole number anywhere in e*/
static bool has_part_number(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type == NODE_NUMBER)
        return !mp_rat_is_integer(e->op.num);
    if(isoptype(e, OP_DIV))
        return true;
    if(e->type != NODE_OPERATOR)
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_part_number(c))
            return true;
    return false;
}

/*a power of a sum with x and a fraction in it, (x - 2/3)^2. (x + 1)^2 reads fine as it is, unless any is set (under a root)*/
static bool has_square_of_sum(pcas_ast_t *e, Symbol var, bool any) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_POW) && isoptype(ast_ChildGet(e, 0), OP_ADD) && has_symbol(ast_ChildGet(e, 0), var) && (any || has_part_number(ast_ChildGet(e, 0))))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_square_of_sum(c, var, any))
            return true;
    return false;
}

/*sums under a power, root or fraction bar with a (x - 2/3)^2 in them get written out, 3x^2 - 4x + 2 over 3(x - 2/3)^2 + 2/3*/
static void expand_bases(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c, *t;
    mp_small whole;
    bool rooted;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        expand_bases(c, var);
    if(!isoptype(e, OP_POW) && !isoptype(e, OP_ROOT) && !isoptype(e, OP_DIV))
        return;
    c = ast_ChildGet(e, isoptype(e, OP_POW) ? 0 : 1); /*a base, a radicand, or what's under the bar*/
    rooted = isoptype(e, OP_ROOT) || (isoptype(e, OP_POW) && !whole_number(ast_ChildGet(e, 1), &whole)); /*sqrt((x + 2)^2 - 4) is sqrt(x^2 + 4x), any square of a sum goes*/
    if(isoptype(c, OP_ADD)) {
        if(integ_numbers_and(c, var) && has_symbol(c, var) && has_square_of_sum(c, var, rooted) && (t = integ_poly_tidy(ast_Copy(c))) != NULL)
            replace_node(c, t);
    }
}

/*x in a bottom somewhere in e*/
static bool var_under_bar(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_DIV) && has_symbol(ast_ChildGet(e, 1), var))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(var_under_bar(c, var))
            return true;
    return false;
}

/*x to a fractional power, or under a root, somewhere in e*/
static bool var_fractional(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return false;
    if((isoptype(e, OP_ROOT) && has_symbol(e, var)) || (isoptype(e, OP_POW) && ast_ChildGet(e, 1)->type == NODE_NUMBER && !mp_rat_is_integer(ast_ChildGet(e, 1)->op.num) && has_symbol(ast_ChildGet(e, 0), var)))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(var_fractional(c, var))
            return true;
    return false;
}

/*c times m worked out, NULL when an x is still under a bar in it. m taken*/
static pcas_ast_t *cleared_by(pcas_ast_t *c, pcas_ast_t *m, Symbol var) {
    pcas_ast_t *t = ast_MakeBinary(OP_MULT, ast_Copy(c), m);

    if(t == NULL)
        return NULL;
    expand(t, EXP_ALL);
    simplify(t, SIMP_ALL);
    if(var_under_bar(t, var)) {
        ast_Cleanup(t);
        return NULL;
    }
    return t;
}

/*sqrt(1 + 1/(4x)) is sqrt(x + 1/4)/sqrt(x), sqrt(1 + 4/(9x^(2/3))) is sqrt(x^(2/3) + 4/9)/x^(1/3). when multiplying the radicand by the bottom clears every x under a bar*/
void integ_roots_over_x(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c, *t, *m, *d;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        integ_roots_over_x(c, var);
    if(ast_ChildLength(e) != 2)
        return;
    if(isoptype(e, OP_ROOT) && is_ast_int(ast_ChildGet(e, 0), 2))
        c = ast_ChildGet(e, 1);
    else if(isoptype(e, OP_POW) && ast_ChildGet(e, 1)->type == NODE_NUMBER && mp_rat_compare_value(ast_ChildGet(e, 1)->op.num, 1, 2) == 0)
        c = ast_ChildGet(e, 0);
    else
        return;
    if(!var_under_bar(c, var) && !has_operator(c, OP_POW)) /*cheap exit before the copy*/
        return;
    c = ast_Copy(c);
    if(c == NULL) /*oom*/
        return;
    simplify(c, SIMP_LIGHT); /*(2x^(2/3)/(3x))^2 + 1 is 4/(9x^(2/3)) + 1*/
    d = ast_Copy(c);
    if(d == NULL) {
        ast_Cleanup(c);
        return;
    }
    comdenom(d, true);
    simplify(d, SIMP_ALL);
    if(isoptype(d, OP_DIV) && !has_symbol(ast_ChildGet(d, 0), var) && has_symbol(ast_ChildGet(d, 1), var)) { /*sqrt(1 + x^2/(1 - x^2)) is 1/sqrt(1 - x^2)*/
        m = ast_Copy(ast_ChildGet(d, 1));
        t = ast_Copy(ast_ChildGet(d, 0));
        if(m == NULL || t == NULL) {
            ast_Cleanup(m);
            ast_Cleanup(t);
            ast_Cleanup(d);
            ast_Cleanup(c);
            return;
        }
        if(t->type == NODE_NUMBER && mp_rat_compare_zero(t->op.num) < 0) { /*-1/(x^2 - 1) is 1/(1 - x^2), the root of a minus sign is an i*/
            t = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), t);
            simplify(t, SIMP_LIGHT);
            m = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), m);
        }
        expand(m, EXP_ALL);
        simplify(m, SIMP_ALL);
        t = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ROOT, ast_MakeInt(2), t), ast_MakeBinary(OP_ROOT, ast_MakeInt(2), m));
        ast_Cleanup(d);
        ast_Cleanup(c);
        if(t == NULL)
            return;
        simplify(t, SIMP_LIGHT);
        replace_node(e, t);
        return;
    }
    ast_Cleanup(d);
    if(!isoptype(c, OP_ADD) || !var_under_bar(c, var)) {
        ast_Cleanup(c);
        return;
    }
    t = cleared_by(c, ast_MakeSymbol(var), var);
    m = NULL;
    if(t != NULL && var_fractional(t, var)) { /*x + 4/9 x^(1/3) is no better than what it started as*/
        ast_Cleanup(t);
        t = NULL;
    }
    if(t == NULL) { /*x didn't do it, the whole bottom might*/
        d = ast_Copy(c);
        comdenom(d, true);
        if(isoptype(d, OP_DIV) && !has_operator(ast_ChildGet(d, 1), OP_ADD)) {
            m = ast_Copy(ast_ChildGet(d, 1));
            t = cleared_by(c, ast_Copy(m), var);
        }
        ast_Cleanup(d);
    } else {
        m = ast_MakeSymbol(var);
    }
    ast_Cleanup(c);
    if(t == NULL) {
        ast_Cleanup(m);
        return;
    }
    m = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ROOT, ast_MakeInt(2), t), ast_MakeBinary(OP_ROOT, ast_MakeInt(2), m));
    if(m == NULL)
        return;
    simplify(m, SIMP_LIGHT); /*sqrt(9x^(2/3)) is 3x^(1/3)*/
    replace_node(e, m);
}

/*F for the integral node I, new. NULL when some piece has no rule. the lines go in s when it isn't NULL*/
static pcas_ast_t *integral_run(pcas_ast_t *I, steps_t *s) {
    pcas_ast_t *cur, *found[STEPS_FOUND_MAX], *x = ast_ChildGet(I, 1), *t, *raw;
    const char *name;
    step_t *l = NULL;
    subs_t subs;
    int n = 0, i, had, parts0, top, rounds = 0, head = -1;
    Symbol round_var = SYM_X;

    subs.n = 0;
    subs.parts = 0;
    subs.lines = s != NULL;
    for(i = 0; i < 4; i++)
        subs.part[i] = NULL;
    t = ast_Copy(ast_ChildGet(I, 0));
    if(t != NULL && x != NULL && x->type == NODE_SYMBOL)
        integ_roots_over_x(t, x->op.symbol);
    if((cur = integ_integral(t, x)) == NULL)
        return NULL;
    subs.all = cur;
    simplify(ast_ChildGet(cur, 0), SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_EVAL); /*sqrt(x) is x^(1/2) for the rules*/
    if(x != NULL && x->type == NODE_SYMBOL && (has_operator(ast_ChildGet(cur, 0), OP_SIN) || has_operator(ast_ChildGet(cur, 0), OP_COS)))
        integ_bases_to_e(ast_ChildGet(cur, 0), x->op.symbol);
    if(x != NULL && x->type == NODE_SYMBOL && has_operator(ast_ChildGet(cur, 0), OP_LOG))
        integ_asinh_logs(ast_ChildGet(cur, 0), x);
    if(s != NULL && (t = ast_Copy(I)) != NULL) {
        simplify(ast_ChildGet(t, 0), SIMP_LIGHT);
        l = steps_expr(s, t);
    }

    while(!pcas_cancelled && (n = steps_find(cur, OP_INTEGRAL, found, 0)) > 0) {
        if(++rounds > ROUNDS_MAX)
            break;
        had = subs.n;
        parts0 = subs.parts;
        round_var = ast_ChildGet(found[0], 1)->op.symbol; /*what this round integrates in, u after a substitution*/
        for(i = 0; i < n && (name = one_rule(found[i], &subs)) != NULL; i++) {
            steps_rule(l, name);
            if(s != NULL && l != NULL && i + 1 < n && subs.n == had && subs.parts == parts0) /*a line a piece, one move each*/
                l = steps_expr(s, ast_Copy(cur));
        }
        if(i < n)
            break;
        raw = s != NULL && l != NULL && subs.n == had && subs.parts == parts0 ? ast_Copy(cur) : NULL; /*before the tidy*/
        simplify(cur, SIMP_LIGHT | SIMP_LIKE_TERMS);
        top = s != NULL ? s->n - 1 : -1; /*the line the rules wnet on*/
        if(subs.part[0] != NULL) {
            if(top >= 0 && subs.parts - parts0 == 1) /*two in a round would be one group for two lines*/
                integ_parts_lines(s, &subs, round_var);
            else
                integ_parts_free(&subs);
        }
        if(had == 0 && subs.n > 0 && top >= 0) { /*first u, working from its u = line on is under the line that took it*/
            head = top;
            steps_in(s);
        }
        for(i = had; i < subs.n && s != NULL; i++) /*u = x^2 on its own line*/
            steps_eq(s, ast_Copy(subs.u[i]), ast_Copy(subs.g[i]));
        if(raw != NULL && !steps_same(raw, cur)) { /*the rules' result as it is, then the tidy of it*/
            l = steps_expr(s, raw);
            steps_rule(l, STEPS_TIDY);
        } else {
            ast_Cleanup(raw);
        }
        if(s != NULL)
            l = steps_expr(s, ast_Copy(cur));
    }
    if(head >= 0)
        steps_out(s);
    if(pcas_cancelled || steps_find(cur, OP_INTEGRAL, found, 0) > 0) /*a piece with no rule*/
        n = -1;
    for(i = subs.n - 1; i >= 0 && n >= 0; i--) { /*the u's go back the other way round, a later u can have earlier one in it*/
        if(integ_is_inverse_trig(subs.g[i]))
            integ_trig_basic(cur);
        substitute(cur, subs.u[i], subs.g[i]);
    }
    for(i = 0; i < subs.n; i++) {
        ast_Cleanup(subs.u[i]);
        ast_Cleanup(subs.g[i]);
    }
    integ_parts_free(&subs); /*a rule loop that broke off before the page wrote them*/
    if(n < 0) {
        ast_Cleanup(cur);
        return NULL;
    }
    if(subs.n > 0) {
        steps_rule(head >= 0 ? &s->line[head] : l, "u = g(x)"); /*a move on the last working line would hide with it*/
        if(s != NULL)
            steps_expr(s, ast_Copy(cur));
    }
    integ_open_inverse_multiples(cur);
    integ_halve_logs(cur);
    expand_bases(cur, x->op.symbol);
    return cur;
}

/*the first try is u-substitution first. sqrt(x^2-4)/x takes u = x^2 and then nothing fits, so the roots of quadratics get another go with the trig way first*/
pcas_ast_t *integ_integral_of(pcas_ast_t *I, steps_t *s) {
    pcas_ast_t *F, *cq[3] = {NULL}, *x = ast_ChildGet(I, 1);
    int n0 = s != NULL ? s->n : 0, i;
    bool retry;

    F = integral_run(I, s);
    if(F != NULL || integ_trig_first || pcas_cancelled)
        return F;
    retry = integ_quad_root(ast_ChildGet(I, 0), x, cq) != NULL || integ_has_inverse_trig(ast_ChildGet(I, 0)); /*x^2 asin(x) by parts leaves x^3/sqrt(1-x^2)*/
    for(i = 0; i < 3; i++)
        ast_Cleanup(cq[i]);
    if(!retry)
        return NULL;
    if(s != NULL)
        steps_cut(s, n0);
    integ_trig_first = true;
    F = integral_run(I, s);
    integ_trig_first = false;
    return F;
}
