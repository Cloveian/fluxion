#include "ast_boxes.h"

#include <string.h>

#include "engine/cas/cas.h"

static const char STR_MINUS[] = { CH_MINUS, '\0' };
static const char STR_CDOT[]  = { CH_CDOT, '\0' };

static int frac_depth;
static bool decimal;    /* the decimal form, numbers come out as 0.333333 */
static pcas_ast_t *fn_var; /* under an integral, limit or derivative: the variable, so a bare f reads f(x) */

bool layout_decimal(bool on) {
    bool was = decimal;

    decimal = on;
    return was;
}

static box_t *wrap(box_kind_t kind, box_t *content, unsigned char level) {
    box_t *b = layout_box(kind, level);

    layout_add(b, content);
    return b;
}

static box_t *pair(box_kind_t kind, box_t *first, box_t *second, unsigned char level) {
    box_t *b = layout_box(kind, level);

    layout_add(b, first);
    layout_add(b, second);
    return b;
}

/* numbers + symbols */

static bool is_negative_number(pcas_ast_t *e) {
    return e != NULL && e->type == NODE_NUMBER && mp_rat_compare_zero(e->op.num) < 0; /* NULL is a product with nothing in it, oom */
}

/* digits of z without its sign. caller frees. */
static char *digits(mp_int z) {
    int len = mp_int_string_len(z, RADIX);
    char *s = malloc(len);

    if(s == NULL) {
        layout_fail();
        return NULL;
    }

    if(mp_int_to_string(z, RADIX, s, len) != MP_OK) {
        free(s);
        layout_fail();
        return NULL;
    }

    if(s[0] == '-')
        memmove(s, s + 1, strlen(s));

    return s;
}

static box_t *build_number(pcas_ast_t *e, unsigned char level) {
    mp_rat r = e->op.num;
    box_t *b;

    if((decimal || is_approx(e)) && !mp_rat_is_integer(r)) {
        char s[24]; /* approx_format writes its own minus, so bail before the one below adds a second */

        approx_format(r, 6, s);
        return layout_text(s, level);
    }

    if(mp_rat_is_integer(r)) {
        char *s;

        mp_rat_reduce(r);
        s = digits(mp_rat_numer_ref(r));
        if(s == NULL)
            return NULL;

        b = layout_text(s, level);
        free(s);
    } else {
        /* canonical form usually makes fractions DIV nodes, but just in case */
        char *num = digits(mp_rat_numer_ref(r));
        char *den = digits(mp_rat_denom_ref(r));

        box_t *top = num ? layout_text(num, level) : NULL;

        if(top != NULL && mp_rat_compare_zero(r) < 0) { /*the minus goes on the top, (-3)/2*/
            box_t *row = layout_box(BOX_ROW, level);

            layout_add(row, layout_text(STR_MINUS, level));
            layout_add(row, top);
            top = row;
        }
        b = (top && den) ? pair(BOX_FRAC, top, layout_text(den, level), level) : NULL;
        free(num);
        free(den);
        return b;
    }

    if(mp_rat_compare_zero(r) < 0) {
        box_t *row = layout_box(BOX_ROW, level);
        layout_add(row, layout_text(STR_MINUS, level));
        layout_add(row, b);
        b = row;
    }

    return b;
}

static box_t *build(pcas_ast_t *e, unsigned char level);
static box_t *wrap(box_kind_t kind, box_t *content, unsigned char level);

static bool is_fn_letter(pcas_ast_t *e) {
    return e->type == NODE_SYMBOL && (e->op.symbol == 'F' || e->op.symbol == 'G' || e->op.symbol == 'H');
}

/* the name of an unknown function, f curly */
static box_t *fn_name(pcas_ast_t *e, unsigned char level) {
    char s[2] = { e->op.symbol == 'F' ? CH_FUNC : (char)(e->op.symbol - 'A' + 'a'), '\0' };

    return layout_text(s, level);
}

/* body built with a bare f in it read as f(var) */
static box_t *build_of(pcas_ast_t *body, pcas_ast_t *var, unsigned char level) {
    pcas_ast_t *was = fn_var;
    box_t *b;

    fn_var = var;
    b = build(body, level);
    fn_var = was;
    return b;
}

static box_t *build_symbol(pcas_ast_t *e, unsigned char level) {
    char s[2];

    if(fn_var != NULL && is_fn_letter(e)) {
        box_t *row = layout_box(BOX_ROW, level);
        pcas_ast_t *var = fn_var;

        fn_var = NULL;
        layout_add(row, fn_name(e, level));
        layout_add(row, wrap(BOX_PARENS, build(var, level), level));
        fn_var = var;
        return row;
    }
    switch(e->op.symbol) {
    case SYM_PI:    s[0] = CH_PI;    break;
    case SYM_THETA: s[0] = CH_THETA; break;
    case SYM_EULER: s[0] = CH_EULER; break;
    case SYM_IMAG:  s[0] = CH_IMAG;  break;
    case SYM_INF:   s[0] = CH_INF;   break;
    case SYM_DNE:   return layout_text("DNE", level);
    default:
        if(sym_name(e->op.symbol) != NULL) { /* a declared name, rate */
            char word[SYM_NAME_LEN + 1];
            const char *name = sym_name(e->op.symbol);
            int i;

            for(i = 0; name[i] != '\0'; i++)
                word[i] = (char)(name[i] - 'A' + 'a');
            word[i] = '\0';
            return layout_text(word, level);
        }
        /* the engine's variables are A-Z, shown lowercase like the nspire.
           there's only one x and it's lowercase, sorry X */
        s[0] = (char)(e->op.symbol - 'A' + 'a');
        break;
    }
    s[1] = '\0';

    return layout_text(s, level);
}

/* when brackets and dots are needed */

static bool parens_as_factor(pcas_ast_t *e) {
    return isoptype(e, OP_ADD);
}

/* -5, or -1*5 the way the parser makes it */
static bool starts_negative(pcas_ast_t *e) {
    return is_negative_number(e) || (isoptype(e, OP_MULT) && is_negative_number(ast_ChildGet(e, 0)));
}

/* as the base of a power or before !: anything that isn't a single symbol,
number or function call. (X+1)^2, (2X)^2, (1/2)^2, (-3)^2 */
static bool parens_as_base(pcas_ast_t *e) {
    if(e == NULL)
        return false;
    if(e->type == NODE_OPERATOR) {
        switch(optype(e)) {
        case OP_ADD: case OP_MULT: case OP_DIV: case OP_POW: case OP_ROOT: case OP_FACTORIAL: case OP_INTEGRAL:
            return true;
        default:
            return false;
        }
    }

    return is_negative_number(e) || (e->type == NODE_NUMBER && !mp_rat_is_integer(e->op.num));
}

/* what's drawn first / last on the baseline */
static pcas_ast_t *first_drawn(pcas_ast_t *e) {
    /* mult too, 2*3*4 parses as (2*3)*4 */
    while(isoptype(e, OP_POW) || isoptype(e, OP_FACTORIAL) || isoptype(e, OP_MULT))
        e = ast_ChildGet(e, 0);
    return e;
}

static pcas_ast_t *last_drawn(pcas_ast_t *e) {
    while(isoptype(e, OP_POW) || isoptype(e, OP_MULT))
        e = ast_ChildGetLast(e);
    return e;
}

/* a dot between two factors only when it'd otherwise read as one number: 2·3, 2·3^X, 3·(1/2). fiddly af */
/* number? i hardly know 'er bwaHAHHa */
static bool needs_dot(pcas_ast_t *factor, pcas_ast_t *next) {
    pcas_ast_t *last = last_drawn(factor), *first = first_drawn(next);

    if(parens_as_factor(factor) || parens_as_factor(next))
        return false;

    if(last->type != NODE_NUMBER || is_ast_int(last, -1))
        return false;

    return first->type == NODE_NUMBER || isoptype(next, OP_DIV);
}

/* --- operators --- */

static box_t *build_parens(pcas_ast_t *e, unsigned char level, bool parens) {
    box_t *b = build(e, level);
    return parens ? wrap(BOX_PARENS, b, level) : b;
}

/* total degree, for ordering terms. x^3 -> 3, 2xy -> 2, 7 -> 0, x^2/(x-3) -> 1 */
static int degree(pcas_ast_t *e) {
    pcas_ast_t *k;
    int d = 0;

    if(e == NULL) /* child never made (oom) */
        return 0;
    switch(e->type) {
    case NODE_SYMBOL:
        /* pi, e, i, theta are constants */
        return e->op.symbol < SYM_IMAG || sym_name(e->op.symbol) != NULL ? 1 : 0;
    case NODE_NUMBER:
        return 0;
    case NODE_OPERATOR:
        break;
    }

    switch(optype(e)) {
    case OP_MULT:
        for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
            d += degree(k);
        return d;
    case OP_ADD:
        for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
            if(degree(k) > d)
                d = degree(k);
        return d;
    case OP_DIV:
        return degree(ast_ChildGet(e, 0)) - degree(ast_ChildGet(e, 1));
    case OP_POW: {
        pcas_ast_t *exp = ast_ChildGet(e, 1);
        int base = degree(ast_ChildGet(e, 0));

        mp_small num, den;

        if(exp != NULL && exp->type == NODE_NUMBER && mp_rat_to_ints(exp->op.num, &num, &den) == MP_OK && den == 1)
            return base * (int)num;
        return base;
    }
    default:
        /* sin(x), ln(x), ...: like a constant, after the polynomial part */
        return 0;
    }
}

static int power_of(pcas_ast_t *e, Symbol s) {
    pcas_ast_t *k;
    int p = 0;

    if(e->type == NODE_SYMBOL)
        return e->op.symbol == s;

    if(isoptype(e, OP_MULT)) {
        for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
            p += power_of(k, s);
        return p;
    }

    /* (x+y) is as much x as its most-x term */
    if(isoptype(e, OP_ADD)) {
        for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
            if(power_of(k, s) > p)
                p = power_of(k, s);
        return p;
    }

    if(isoptype(e, OP_POW) && power_of(ast_ChildGet(e, 0), s) > 0)
        return degree(e);

    return 0;
}

/* same degree, go alphabetical like a dictionary. x^2 before xy before y^2 */
static bool comes_before(pcas_ast_t *a, pcas_ast_t *b) {
    int s;

    for(s = SYM_A; s < SYM_NAME0 + SYM_NAMES_MAX; s = s == SYM_Z ? SYM_NAME0 : s + 1) {
        int pa = power_of(a, (Symbol)s), pb = power_of(b, (Symbol)s);
        if(pa != pb)
            return pa > pb;
    }
    return false;
}

static box_t *build_add(pcas_ast_t *e, unsigned char level) {
    /* absolute_val() changes the node, so work on a copy */
    pcas_ast_t *copy = ast_Copy(e), *child;
    box_t *row = layout_box(BOX_ROW, level);
    int space = LAYOUT_SPACE(level);
    unsigned n = ast_ChildLength(copy), i, j;
    pcas_ast_t **terms = malloc(n * sizeof(pcas_ast_t *));
    int *degrees = malloc(n * sizeof(int));

    if(terms == NULL || degrees == NULL) {
        free(terms);
        free(degrees);
        ast_Cleanup(copy);
        layout_fail();
        return row;
    }

    /* highest degree first, like a textbook. x^3 + x^2 - 8x - 12.
       insertion sort, so terms of equal degree keep the engine's order. */
    for(i = 0, child = ast_ChildGet(copy, 0); child != NULL; child = child->next, i++) {
        int d = degree(child);

        for(j = i; j > 0 && (degrees[j - 1] < d ||
                             (degrees[j - 1] == d && comes_before(child, terms[j - 1]))); j--) {
            terms[j] = terms[j - 1];
            degrees[j] = degrees[j - 1];
        }
        terms[j] = child;
        degrees[j] = d;
    }

    for(i = 0; i < n; i++) {
        child = terms[i];

        if(i > 0) {
            bool minus = absolute_val(child);

            layout_add(row, layout_space(space));
            layout_add(row, layout_text(minus ? STR_MINUS : "+", level));
            layout_add(row, layout_space(space));
        }

        layout_add(row, build(child, level));
    }

    free(terms);
    free(degrees);
    ast_Cleanup(copy);
    return row;
}

/* next factor after c that gets drawn, 1s are skipped */
static pcas_ast_t *next_drawn(pcas_ast_t *c) {
    for(c = c->next; c != NULL && is_ast_int(c, 1); c = c->next)
        ;
    return c;
}

/* 1 after a number is one that was put in (2*1) and stays, any other 1 is skipped */
static bool one_stays(pcas_ast_t *prev, pcas_ast_t *c) {
    return prev != NULL && prev->type == NODE_NUMBER && c != NULL && is_ast_int(c, 1);
}

static box_t *build_mult(pcas_ast_t *e, unsigned char level) {
    pcas_ast_t *first = ast_ChildGet(e, 0), *child, *after, *prev = NULL;
    box_t *row = layout_box(BOX_ROW, level);
    int real = 0;   /* factors that aren't 1 or -1 */

    for(child = first; child != NULL; child = child->next)
        if(!is_ast_int(child, 1) && !is_ast_int(child, -1))
            real++;

    for(child = first; child != NULL; child = child->next) {
        /* only a leading -1 is the minus sign, one further along is a factor in brackets (2*-1) */
        if(is_ast_int(child, -1) && child == first) {
            layout_add(row, layout_text(STR_MINUS, level));
            /* -1 on its own (or times 1) still needs its 1 */
            if(real == 0) {
                layout_add(row, layout_text("1", level));
                real = -1;
            }
            continue;
        }

        if(is_ast_int(child, 1)) {
            if(real == 0) {
                layout_add(row, layout_text("1", level));
                real = -1;
            } else if(one_stays(prev, child)) {
                layout_add(row, layout_text("1", level));
                if(child->next != NULL)
                    layout_add(row, layout_text(STR_CDOT, level));
            }
            continue;
        }

        /* a minus past the first factor, or 4*2*-5 looks like 4*2 - 5. an integral with more after it, or 2∫x dx y */
        layout_add(row, build_parens(child, level, parens_as_factor(child) || (child != first && starts_negative(child))
                                            || (child->next != NULL && isoptype(child, OP_INTEGRAL))));
        prev = child;

        after = next_drawn(child);
        if(one_stays(child, child->next) || (after != NULL && needs_dot(child, after)))
            layout_add(row, layout_text(STR_CDOT, level));
    }

    return row;
}

static box_t *build_call(const char *name, bool inverse, box_t *content, unsigned char level) {
    box_t *row = layout_box(BOX_ROW, level);
    box_t *head = layout_text(name, level);

    if(inverse) {
        char minus_one[3];

        minus_one[0] = CH_MINUS;
        minus_one[1] = '1';
        minus_one[2] = '\0';
        head = pair(BOX_SUP, head, layout_text(minus_one, level + 1), level);
    }

    layout_add(row, head);
    /* ln|x| instead of ln(|x|), the bars already do the brackets' job */
    if(content != NULL && content->kind == BOX_ABS)
        layout_add(row, content);
    else
        layout_add(row, wrap(BOX_PARENS, content, level));
    return row;
}

static box_t *build_log(pcas_ast_t *e, unsigned char level) {
    pcas_ast_t *base = ast_ChildGet(e, 0), *arg = ast_ChildGet(e, 1);
    box_t *row;

    if(base->type == NODE_SYMBOL && base->op.symbol == SYM_EULER)
        return build_call("ln", false, build(arg, level), level);

    if(is_ast_int(base, 10))
        return build_call("log", false, build(arg, level), level);

    row = layout_box(BOX_ROW, level);
    layout_add(row, pair(BOX_SUB, layout_text("log", level), build(base, level + 1), level));
    layout_add(row, wrap(BOX_PARENS, build(arg, level), level));
    return row;
}

static box_t *build_deriv(pcas_ast_t *e, unsigned char level) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *var = ast_ChildGet(e, 1), *at = ast_ChildGet(e, 2);
    box_t *row = layout_box(BOX_ROW, level);
    box_t *dvar;

    /* an unknown function's slope at a point reads f'(2), the way a table gives it */
    if(isoptype(f, OP_APPLY) && ast_Compare(ast_ChildGet(f, 1), var) && !ast_Compare(var, at)) {
        layout_add(row, fn_name(ast_ChildGet(f, 0), level));
        layout_add(row, layout_text("'", level));
        layout_add(row, wrap(BOX_PARENS, build(at, level), level));
        return row;
    }

    dvar = layout_box(BOX_ROW, level);
    layout_add(dvar, layout_text("d", level));
    layout_add(dvar, build(var, level));
    layout_add(row, pair(BOX_FRAC, layout_text("d", level), dvar, level));
    layout_add(row, wrap(BOX_PARENS, build_of(f, var, level), level));

    /* evaluated somewhere other than the variable itself: |X=3 */
    if(!ast_Compare(var, at)) {
        box_t *where = layout_box(BOX_ROW, level + 1);

        layout_add(where, build(var, level + 1));
        layout_add(where, layout_text("=", level + 1));
        layout_add(where, build(at, level + 1));
        layout_add(row, pair(BOX_SUB, layout_text("|", level), where, level));
    }

    return row;
}

/* lim with x->a lowered next to it like a log's base, then (f) */
static box_t *build_limit(pcas_ast_t *e, unsigned char level) {
    box_t *row = layout_box(BOX_ROW, level), *to = layout_box(BOX_ROW, level + 1);
    char arrow[2] = { CH_ARROW, '\0' };
    int dir = limit_side(e);

    layout_add(to, build(ast_ChildGet(e, 1), level + 1));
    layout_add(to, layout_text(arrow, level + 1));
    if(dir == 1 || dir == -1) /* one side, 0+ or 0- */
        layout_add(to, pair(BOX_SUP, build(ast_ChildGet(e, 2), level + 1), layout_text(dir > 0 ? "+" : "-", level + 2), level + 1));
    else
        layout_add(to, build(ast_ChildGet(e, 2), level + 1));
    if(dir == 2) { /* limit(x,x,0,2) stays a limit, shown as typed */
        layout_add(to, layout_text(",", level + 1));
        layout_add(to, build(ast_ChildGet(e, 3), level + 1));
    }
    layout_add(row, pair(BOX_SUB, layout_text("lim", level), to, level));
    layout_add(row, wrap(BOX_PARENS, build_of(ast_ChildGet(e, 0), ast_ChildGet(e, 1), level), level));
    return row;
}

/* ∫f dx, a definite one with b over a stacked beside the sign. as sub and sup the 3 of 0 to 3 read like 3x^2 */
static box_t *build_integral(pcas_ast_t *e, unsigned char level) {
    box_t *sign = layout_box(BOX_INTEGRAL, level), *body = layout_box(BOX_ROW, level), *f, *d = layout_box(BOX_ROW, level);

    f = build_of(ast_ChildGet(e, 0), ast_ChildGet(e, 1), level);
    if(isoptype(ast_ChildGet(e, 0), OP_ADD))
        f = wrap(BOX_PARENS, f, level);
    layout_add(d, layout_text("d", level));
    layout_add(d, build(ast_ChildGet(e, 1), level));
    layout_add(body, f);
    layout_add(body, layout_space(3));
    layout_add(body, d);
    layout_add(sign, body);
    if(ast_ChildLength(e) == 4) {
        layout_add(sign, build(ast_ChildGet(e, 3), level + 1));
        layout_add(sign, build(ast_ChildGet(e, 2), level + 1));
    }
    return sign;
}

static box_t *build_operator(pcas_ast_t *e, unsigned char level) {
    pcas_ast_t *a = ast_ChildGet(e, 0), *b = a != NULL ? a->next : NULL;

    switch(optype(e)) {
    case OP_ADD:
        return build_add(e, level);
    case OP_MULT:
        return build_mult(e, level);
    case OP_DIV: {
        /* stacked, so neither side needs brackets. a fraction inside a fraction
           drops a size, so the main bar stays easy to find. */
        unsigned char inner = frac_depth > 0 ? level + 1 : level;
        box_t *num, *den;

        /* in decimal a/b of two plain numbers is just one number, no bar */
        if(decimal && a->type == NODE_NUMBER && b->type == NODE_NUMBER) {
            mp_rat q = num_Copy(a->op.num);
            char s[24];

            mp_rat_div(q, b->op.num, q);
            approx_format(q, 6, s);
            num_Cleanup(q);
            return layout_text(s, level);
        }

        frac_depth++;
        num = build(a, inner);
        den = build(b, inner);
        frac_depth--;
        return pair(BOX_FRAC, num, den, inner);
    }
    case OP_POW:
        return pair(BOX_SUP, build_parens(a, level, parens_as_base(a)), build(b, level + 1), level);
    case OP_ROOT:
        /* a = index, b = radicand */
        return pair(BOX_ROOT, build(b, level), is_ast_int(a, 2) ? NULL : build(a, level + 1), level);
    case OP_LOG:
        return build_log(e, level);
    case OP_DERIV:
        return build_deriv(e, level);
    case OP_LIMIT:
        return build_limit(e, level);
    case OP_INTEGRAL:
        return build_integral(e, level);
    case OP_FACTORIAL:
        return pair(BOX_ROW, build_parens(a, level, parens_as_base(a)), layout_text("!", level), level);
    case OP_ABS:
        return wrap(BOX_ABS, build(a, level), level);
    case OP_INT:      return build_call("int",  false, build(a, level), level);
    case OP_SIN:      return build_call("sin",  false, build(a, level), level);
    case OP_SIN_INV:  return build_call("sin",  true,  build(a, level), level);
    case OP_COS:      return build_call("cos",  false, build(a, level), level);
    case OP_COS_INV:  return build_call("cos",  true,  build(a, level), level);
    case OP_TAN:      return build_call("tan",  false, build(a, level), level);
    case OP_TAN_INV:  return build_call("tan",  true,  build(a, level), level);
    case OP_COT:      return build_call("cot",  false, build(a, level), level);
    case OP_SEC:      return build_call("sec",  false, build(a, level), level);
    case OP_CSC:      return build_call("csc",  false, build(a, level), level);
    case OP_COT_INV:  return build_call("cot",  true,  build(a, level), level);
    case OP_SEC_INV:  return build_call("sec",  true,  build(a, level), level);
    case OP_CSC_INV:  return build_call("csc",  true,  build(a, level), level);
    case OP_SINH:     return build_call("sinh", false, build(a, level), level);
    case OP_SINH_INV: return build_call("sinh", true,  build(a, level), level);
    case OP_COSH:     return build_call("cosh", false, build(a, level), level);
    case OP_COSH_INV: return build_call("cosh", true,  build(a, level), level);
    case OP_TANH:     return build_call("tanh", false, build(a, level), level);
    case OP_TANH_INV: return build_call("tanh", true,  build(a, level), level);
    case OP_CEIL:     return build_call("ceil", false, build(a, level), level);
    case OP_ROUND:    return build_call("round", false, build(a, level), level);
    case OP_SIGN:     return build_call("sign", false, build(a, level), level);
    case OP_CONJ:     return build_call("conj", false, build(a, level), level);
    case OP_RE:       return build_call("re", false, build(a, level), level);
    case OP_IM:       return build_call("im", false, build(a, level), level);
    case OP_ARG:      return build_call("arg", false, build(a, level), level);
    case OP_APPLY: { /* f(u) */
        box_t *row = layout_box(BOX_ROW, level);

        layout_add(row, is_fn_letter(a) ? fn_name(a, level) : build(a, level));
        layout_add(row, wrap(BOX_PARENS, build(ast_ChildGet(e, 1), level), level));
        return row;
    }
    case OP_GCD: case OP_LCM: case OP_NCR: case OP_NPR: case OP_MOD: case OP_MIN: case OP_MAX: {
        /* left alone when they had letters in, gcd(x,6). shown how they're typed */
        static const char *const two[] = { "gcd", "lcm", "nCr", "nPr", "mod", "min", "max" };
        box_t *args = layout_box(BOX_ROW, level);

        layout_add(args, build(a, level));
        layout_add(args, layout_text(",", level));
        layout_add(args, build(b, level));
        return build_call(two[optype(e) >= OP_MOD ? optype(e) - OP_MOD + 4 : optype(e) - OP_GCD], false, args, level);
    }
    default:
        return layout_text("?", level);
    }
}

static box_t *build(pcas_ast_t *e, unsigned char level) {
    if(e == NULL)
        return layout_text("?", level);

    switch(e->type) {
    case NODE_NUMBER:   return build_number(e, level);
    case NODE_SYMBOL:   return build_symbol(e, level);
    case NODE_OPERATOR: return build_operator(e, level);
    }

    return NULL;
}


box_t *layout_build(pcas_ast_t *e, const layout_font_t *font) {
    box_t *b;

    layout_oom(true);
    frac_depth = 0;
    b = build(e, 0);

    if(layout_oom(false) || b == NULL) {
        layout_free(b);
        return NULL;
    }

    layout_finish(b, font);
    return b;
}

box_t *layout_evaluated(pcas_ast_t *body, pcas_ast_t *lo, pcas_ast_t *hi, const layout_font_t *font) {
    box_t *b = layout_box(BOX_EVAL, 0);

    layout_oom(true);
    frac_depth = 0;
    layout_add(b, build(body, 0));
    layout_add(b, build(hi, 1));
    layout_add(b, build(lo, 1));
    if(layout_oom(false)) {
        layout_free(b);
        return NULL;
    }
    layout_finish(b, font);
    return b;
}

box_t *layout_sum(pcas_ast_t *body, Symbol k, pcas_ast_t *lo, pcas_ast_t *hi, const layout_font_t *font) {
    box_t *sum = layout_box(BOX_SUM, 0), *low = layout_box(BOX_ROW, 1), *inside;
    pcas_ast_t *letter = ast_MakeSymbol(k);

    layout_oom(true);
    frac_depth = 0;
    inside = build(body, 0);
    layout_add(sum, body != NULL && isoptype(body, OP_ADD) ? wrap(BOX_PARENS, inside, 0) : inside);
    layout_add(sum, build(hi, 1));
    layout_add(low, build(letter, 1));
    layout_add(low, layout_space(LAYOUT_SPACE(1)));
    layout_add(low, layout_text("=", 1));
    layout_add(low, layout_space(LAYOUT_SPACE(1)));
    layout_add(low, build(lo, 1));
    layout_add(sum, low);
    ast_Cleanup(letter);
    if(layout_oom(false)) {
        layout_free(sum);
        return NULL;
    }
    layout_finish(sum, font);
    return sum;
}

