#include "shared.h"

static bool gm_letter(Symbol s) {
    return sym_is_variable(s); /*i has its own power rules, pi and e can go the slow way*/
}

/*outer is the power it's under, the canonical form writes x^2z^2 as (xz)^2*/
static bool gm_term(gm_t *m, pcas_ast_t *e, mp_small outer) {
    pcas_ast_t *base = e;
    mp_small p = 1;
    int i;

    if(e->type == NODE_NUMBER) {
        if(m->num != NULL || !mp_rat_is_integer(e->op.num) || outer != 1)
            return false;
        m->num = e;
        return true;
    }

    if(isoptype(e, OP_POW)) {
        pcas_ast_t *power = ast_ChildGet(e, 1), *k;

        base = ast_ChildGet(e, 0);
        if(power == NULL || power->type != NODE_NUMBER || !mp_rat_is_integer(power->op.num)
            || mp_int_to_int(&power->op.num->num, &p) != MP_OK || p < 1)
            return false;
        if(isoptype(base, OP_MULT)) {
            for(k = ast_ChildGet(base, 0); k != NULL; k = k->next)
                if(!gm_term(m, k, outer * p))
                    return false;
            return true;
        }
    }

    if(base == NULL || base->type != NODE_SYMBOL || !gm_letter(base->op.symbol) || m->count == GM_MAX)
        return false;
    for(i = 0; i < m->count; i++)
        if(m->sym[i] == base->op.symbol)
            return false; /*XX isn't simplified yet, not my problem*/

    m->sym[m->count] = base->op.symbol;
    m->pow[m->count++] = p * outer;
    return true;
}

bool factor_gm_read(pcas_ast_t *e, gm_t *m) {
    pcas_ast_t *child;

    m->num = NULL;
    m->count = 0;
    if(!isoptype(e, OP_MULT))
        return gm_term(m, e, 1);
    for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
        if(!gm_term(m, child, 1))
            return false;
    return true;
}

/*f is a number, a letter or a letter to a whole power (a product of those to one), its letters added into m. K*K counts as K^2, XX isn't simplified yet*/
static bool sig_factor(gm_t *m, pcas_ast_t *f, mp_small outer) {
    pcas_ast_t *base = f, *k;
    mp_small p = 1;
    int i;

    if(f->type == NODE_NUMBER)
        return true;
    if(isoptype(f, OP_POW)) {
        pcas_ast_t *power = ast_ChildGet(f, 1);

        base = ast_ChildGet(f, 0);
        if(power == NULL || power->type != NODE_NUMBER || !mp_rat_is_integer(power->op.num)
            || mp_int_to_int(&power->op.num->num, &p) != MP_OK || p < 1)
            return false;
        if(isoptype(base, OP_MULT)) {
            for(k = ast_ChildGet(base, 0); k != NULL; k = k->next)
                if(!sig_factor(m, k, outer * p))
                    return false;
            return true;
        }
    }
    if(base == NULL || base->type != NODE_SYMBOL || !gm_letter(base->op.symbol))
        return false;
    for(i = 0; i < m->count && m->sym[i] != base->op.symbol; i++)
        ;
    if(i == m->count) {
        if(m->count == GM_MAX)
            return false;
        m->sym[m->count] = base->op.symbol;
        m->pow[m->count++] = 0;
    }
    m->pow[i] += p * outer;
    return true;
}

/*one number for the letters and their powers, 0 when e isn't that. two terms with different ones can't have a rational ratio, so a/g and b/g aren't both numbers. never 0 for a monomial*/
unsigned long factor_mono_sig(pcas_ast_t *e) {
    gm_t m;
    pcas_ast_t *k;
    unsigned long h;
    int i;

    m.num = NULL;
    m.count = 0;
    if(isoptype(e, OP_MULT)) {
        for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
            if(!sig_factor(&m, k, 1))
                return 0;
    } else if(!sig_factor(&m, e, 1)) {
        return 0;
    }
    h = (unsigned long)m.count * 40503UL;
    for(i = 0; i < m.count; i++)
        h += ((unsigned long)m.sym[i] * 2654435761UL) ^ ((unsigned long)m.pow[i] * 40499UL);
    return h | 1;
}

/*every letter in both with the same power, the numbers don't matter*/
bool factor_gm_same_letters(gm_t *a, gm_t *b) {
    int i, j;

    if(a->count != b->count)
        return false;
    for(i = 0; i < a->count; i++) {
        for(j = 0; j < b->count && !(a->sym[i] == b->sym[j] && a->pow[i] == b->pow[j]); j++)
            ;
        if(j == b->count)
            return false;
    }
    return true;
}

/*number gcd (a missing number is 1, so only when both have one), then each shared letter
to the smaller power. the tree comes out the same as gcd() gives*/
pcas_ast_t *factor_gm_gcd(gm_t *a, gm_t *b) {
    pcas_ast_t *ret = ast_MakeOperator(OP_MULT), *first;
    int i, j;

    if(a->num != NULL && b->num != NULL && mp_rat_compare(a->num->op.num, b->num->op.num) == 0) {
        ast_ChildAppend(ret, ast_Copy(a->num)); /*the slow one's equal-trees shortcut keeps the sign, gcd(-X,-1) is -1*/
    } else if(a->num != NULL && b->num != NULL) {
        mp_rat g = num_FromInt(1);

        mp_int_gcd(&a->num->op.num->num, &b->num->op.num->num, &g->num);
        ast_ChildAppend(ret, ast_MakeNumber(g));
    }

    for(i = 0; i < a->count; i++)
        for(j = 0; j < b->count; j++) {
            mp_small p;

            if(a->sym[i] != b->sym[j])
                continue;
            p = a->pow[i] < b->pow[j] ? a->pow[i] : b->pow[j];
            if(p == 1)
                ast_ChildAppend(ret, ast_MakeSymbol(a->sym[i]));
            else
                ast_ChildAppend(ret, ast_MakeBinary(OP_POW, ast_MakeSymbol(a->sym[i]), ast_MakeNumber(num_FromInt(p))));
        }

    /*the simplify at the end of gcd() only drops a 1 and unwraps a lone factor on these (side by side over every test)*/
    first = ast_ChildGet(ret, 0);
    if(first != NULL && first->type == NODE_NUMBER && mp_rat_compare_value(first->op.num, 1, 1) == 0)
        ast_Cleanup(ast_ChildRemoveIndex(ret, 0));
    if(ast_ChildLength(ret) == 0) {
        ast_Cleanup(ret);
        return ast_MakeNumber(num_FromInt(1));
    }
    if(ast_ChildLength(ret) == 1) {
        first = ast_ChildRemoveIndex(ret, 0);
        ast_Cleanup(ret);
        return first;
    }
    return ret;
}

/*a/g for compare(), when both are monomials and it comes out whole. NULL and compare
does the divide and simplify itself, that was the other 20ms of the sort*/
pcas_ast_t *gm_div(pcas_ast_t *a, pcas_ast_t *g) {
    gm_t ma, mg;
    pcas_ast_t *ret;
    mp_rat q;
    int i, j, left = 0;

    if(pcas_cancelled || a == NULL || g == NULL || !factor_gm_read(a, &ma) || !factor_gm_read(g, &mg))
        return NULL;

    /*a letter of g that a doesnt have (or has lower) leaves a negative power, not a monomial anymore*/
    for(j = 0; j < mg.count; j++) {
        for(i = 0; i < ma.count && ma.sym[i] != mg.sym[j]; i++)
            ;
        if(i == ma.count || ma.pow[i] < mg.pow[j])
            return NULL;
    }

    q = num_FromInt(1);
    if(q == NULL) /*oom*/
        return NULL;
    if(ma.num != NULL)
        mp_rat_copy(ma.num->op.num, q);
    /*a negative g comes out of the slow one as -1*(-1*Y^3), not copying that, it can go the slow way*/
    if(mg.num != NULL && (mp_rat_compare_zero(mg.num->op.num) <= 0 || mp_rat_div(q, mg.num->op.num, q) != MP_OK)) {
        num_Cleanup(q);
        return NULL;
    }
    if(!mp_rat_is_integer(q)) {
        num_Cleanup(q);
        return NULL;
    }

    ret = ast_MakeOperator(OP_MULT);
    if(ret == NULL) {
        num_Cleanup(q);
        return NULL;
    }
    if(mp_rat_compare_value(q, 1, 1) != 0) {
        ast_ChildAppend(ret, ast_MakeNumber(q));
        left++;
    } else {
        num_Cleanup(q);
    }

    for(i = 0; i < ma.count; i++) {
        mp_small p = ma.pow[i];

        for(j = 0; j < mg.count; j++)
            if(mg.sym[j] == ma.sym[i])
                p -= mg.pow[j];
        if(p == 0)
            continue;
        ast_ChildAppend(ret, p == 1 ? ast_MakeSymbol(ma.sym[i])
            : ast_MakeBinary(OP_POW, ast_MakeSymbol(ma.sym[i]), ast_MakeNumber(num_FromInt(p))));
        left++;
    }

    if(pcas_cancelled) { /*an append above was a NULL*/
        ast_Cleanup(ret);
        return NULL;
    }

    /*same shape as the divide and simplify gave, the sort order hangs on it. a MULT stays a
    MULT even with one letter left (no commutative pass), but eval folds a lone number out, and
    one letter left of anything that wasn't a MULT comes back bare. (xz)^2/x keeps both or the sort hangs*/
    if(left == 0) {
        ast_Cleanup(ret);
        return ast_MakeNumber(num_FromInt(1));
    }
    if(left == 1 && (!isoptype(a, OP_MULT) || ast_ChildGet(ret, 0)->type == NODE_NUMBER)) {
        pcas_ast_t *only = ast_ChildRemoveIndex(ret, 0);

        ast_Cleanup(ret);
        return only;
    }
    return ret;
}

/*Fluxion: p more of letter s, false past GM_MAX letters*/
static bool gm_add(gm_t *m, Symbol s, mp_small p) {
    int i;

    for(i = 0; i < m->count && m->sym[i] != s; i++)
        ;
    if(i == m->count) {
        if(m->count == GM_MAX)
            return false;
        m->sym[m->count] = s;
        m->pow[m->count++] = 0;
    }
    m->pow[i] += p;
    return true;
}

/*the letters of a monomial and their powers for gm_order, the number doesn't matter.
-x, x/2 and (xz)^2 count too, that's what the sort sees*/
static bool gm_letters(gm_t *m, pcas_ast_t *e, mp_small outer) {
    pcas_ast_t *k;
    mp_small p;

    if(e->type == NODE_NUMBER)
        return true;
    if(e->type == NODE_SYMBOL)
        return gm_letter(e->op.symbol) && gm_add(m, e->op.symbol, outer);
    if(isoptype(e, OP_MULT)) {
        for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
            if(!gm_letters(m, k, outer))
                return false;
        return true;
    }
    if(isoptype(e, OP_DIV))
        return ast_ChildGet(e, 1)->type == NODE_NUMBER && gm_letters(m, ast_ChildGet(e, 0), outer);
    if(isoptype(e, OP_POW)) {
        k = ast_ChildGet(e, 1);
        if(k->type != NODE_NUMBER || !mp_rat_is_integer(k->op.num) || mp_int_to_int(&k->op.num->num, &p) != MP_OK
           || p < 1 || p > 1000 || outer > 1000) /*so outer * p can't overflow a 32 bit long, nobody types x^1000 in a sum*/
            return false;
        return gm_letters(m, ast_ChildGet(e, 0), outer * p);
    }
    return false;
}

static mp_small gm_pow(const gm_t *m, Symbol s) {
    int i;

    for(i = 0; i < m->count; i++)
        if(m->sym[i] == s)
            return m->pow[i];
    return 0;
}

static bool gm_split(gm_split_t *t, pcas_ast_t *e) {
    pcas_ast_t *k;
    gm_t one;
    int i;

    if(isoptype(e, OP_DIV) && ast_ChildGet(e, 1)->type == NODE_NUMBER) /*Fluxion: (xpi)/3 sorts like xpi, as one lump against 5pi it went round*/
        e = ast_ChildGet(e, 0);
    k = isoptype(e, OP_MULT) ? ast_ChildGet(e, 0) : e;
    t->m.count = t->nrest = 0;
    for(; k != NULL; k = k == e ? NULL : k->next) {
        one.count = 0;
        if(!gm_letters(&one, k, 1)) {
            if(t->nrest == GM_MAX)
                return false;
            t->rest[t->nrest++] = k;
            continue;
        }
        for(i = 0; i < one.count; i++)
            if(!gm_add(&t->m, one.sym[i], one.pow[i]))
                return false;
    }
    return true;
}

bool gm_order(pcas_ast_t *a, pcas_ast_t *b, int *val) {
    gm_split_t ta, tb;
    mp_small da = 0, db = 0, pa, pb;
    int i, s;

    if(!gm_split(&ta, a) || !gm_split(&tb, b))
        return false;
    if(ta.m.count == 0 && tb.m.count == 0)
        return false; /*no letters either side, the old way: 1-ln(x) stays like that, and sin(x) vs pi here went round*/
    for(i = 0; i < ta.m.count; i++)
        da += ta.m.pow[i];
    for(i = 0; i < tb.m.count; i++)
        db += tb.m.pow[i];
    *val = da > db ? -1 : da < db ? 1 : 0;
    for(s = SYM_A; *val == 0 && s < SYM_NAME0 + SYM_NAMES_MAX; s = s == SYM_THETA ? SYM_NAME0 : s + 1) {
        if(!gm_letter((Symbol)s))
            continue;
        pa = gm_pow(&ta.m, (Symbol)s);
        pb = gm_pow(&tb.m, (Symbol)s);
        *val = pa > pb ? -1 : pa < pb ? 1 : 0;
    }
    /*same letters, then the one with more else to it first like the old compare had numbers
      last, then the else factor by factor the old way, it never sees a monomial there*/
    if(*val == 0 && ta.nrest != tb.nrest)
        *val = ta.nrest > tb.nrest ? -1 : 1;
    for(i = 0; *val == 0 && i < ta.nrest; i++)
        *val = compare(ta.rest[i], tb.rest[i], true);
    /*just the numbers apart (2 and 3, 2x and 3x) is the old way's, compare() sorts the powers
      in e^(2x)+e^(3x) through here too. not with an else part, that went round forever*/
    return *val != 0 || ta.nrest != 0;
}

/*Fluxion: the root bit of simplify_normalize, on one node*/
pcas_ast_t *factor_root_as_pow(pcas_ast_t *e) {
    if(!isoptype(e, OP_ROOT))
        return ast_Copy(e);
    return ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(e, 1)),
        ast_MakeBinary(OP_DIV, ast_MakeNumber(num_FromInt(1)), ast_Copy(ast_ChildGet(e, 0))));
}
