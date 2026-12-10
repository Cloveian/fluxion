#include "shared.h"

/*Fluxion: t/g, new. a monomial *dih*vides straight off*/
static pcas_ast_t *quotient(pcas_ast_t *t, pcas_ast_t *g) {
    pcas_ast_t *q = gm_div(t, g);

    if(q == NULL) {
        q = ast_MakeBinary(OP_DIV, ast_Copy(t), ast_Copy(g));
        simplify(q, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
    }
    return q;
}

/*Fluxion: what every term has, out front. YX^2+XY+Y is Y(X^2+X+1), pairing two at a time makes XY+Y(X^2+1)*/
bool factor_take_common(pcas_ast_t *e) {
    pcas_ast_t *g = factor_gcd_add(e, ast_ChildGet(e, 0)), *rest, *t;

    if(g != NULL)
        simplify(g, SIMP_ALL ^ SIMP_ID_ALL); /*what gcd() does to its answer*/
    if(g == NULL || is_ast_int(g, 1) || (isoptype(g, OP_DIV) && (ast_ChildGet(g, 1) == NULL || ast_ChildGet(g, 1)->type != NODE_NUMBER))) { /*a shared 1/(X+3) is comdenom's, 1/2 is fine*/
        ast_Cleanup(g);
        return false;
    }

    rest = ast_MakeOperator(OP_ADD);
    if(rest == NULL) { /*oom*/
        ast_Cleanup(g);
        return false;
    }
    for(t = ast_ChildGet(e, 0); t != NULL; t = t->next)
        ast_ChildAppend(rest, quotient(t, g));
    replace_node(e, ast_MakeBinary(OP_MULT, g, rest));
    simplify(e, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL); /*the pairing does the same, or 1/2 out front prints (X+Y+Z)1/2*/
    return true;
}

/*Fluxion: a+b as *g times the sum handed back, both new. *g is 1 when they share nothing*/
static pcas_ast_t *pair_rest(pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t **g) {
    pcas_ast_t *s = ast_MakeOperator(OP_ADD);

    *g = gcd(a, b);
    if(s == NULL || *g == NULL) /*oom, take_pairs gives up*/
        return s;
    ast_ChildAppend(s, quotient(a, *g));
    ast_ChildAppend(s, quotient(b, *g));
    simplify(s, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
    return s;
}

/*Fluxion: grouping, four terms as two pairs with the same sum left. X^2+XY_X_Y is X(X+Y)_(X+Y), so (X_1)(X+Y)*/
bool factor_take_pairs(pcas_ast_t *e) {
    static const int split[3][4] = {{0, 1, 2, 3}, {0, 2, 1, 3}, {0, 3, 1, 2}};
    pcas_ast_t *t[4], *g1, *g2, *s1, *s2;
    int i, k;

    if(!isoptype(e, OP_ADD) || ast_ChildLength(e) != 4 || factor_one_letter_poly(e))
        return false;
    for(i = 0; i < 4; i++)
        t[i] = ast_ChildGet(e, i);
    for(k = 0; k < 3 && !pcas_check(); k++) {
        s1 = pair_rest(t[split[k][0]], t[split[k][1]], &g1);
        s2 = pair_rest(t[split[k][2]], t[split[k][3]], &g2);

        if(!pcas_cancelled && isoptype(s1, OP_ADD) && (ast_Compare(s1, s2) || factor_opposite(s1, s2))) { /*cancelled, any of the four can be NULL*/
            if(!ast_Compare(s1, s2))
                g2 = ast_MakeBinary(OP_MULT, ast_MakeNumber(num_FromInt(-1)), g2);
            ast_Cleanup(s2);
            replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_ADD, g1, g2), s1));
            simplify(e, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
            return true;
        }
        ast_Cleanup(g1);
        ast_Cleanup(g2);
        ast_Cleanup(s1);
        ast_Cleanup(s2);
    }
    return false;
}

/*Fluxion: A/D and B/D give gcd(A,B)/D with D as is, NULL when the bottoms differ. gcd() simplifies its answer (4(X_1) -> 4X_4) so A/D never cancelled it and 1/D+X/D grew a D^2*/
static pcas_ast_t *gcd_same_bottom(pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *top, *ret = NULL, *sa = ast_SplitFraction(a), *sb = ast_SplitFraction(b); /*a 1/2 is a 1 over a 2 here*/

    if(sa != NULL)
        a = sa;
    if(sb != NULL)
        b = sb;
    if(isoptype(a, OP_DIV) && isoptype(b, OP_DIV) && ast_Compare(ast_ChildGet(a, 1), ast_ChildGet(b, 1))) {
        top = gcd(ast_ChildGet(a, 0), ast_ChildGet(b, 0));
        if(top != NULL) /*oom*/
            ret = ast_MakeBinary(OP_DIV, top, ast_Copy(ast_ChildGet(a, 1)));
    }
    ast_Cleanup(sa);
    ast_Cleanup(sb);
    return ret;
}

/*Fluxion: a fraction with something other than a number on the bottom*/
static bool letter_div(pcas_ast_t *p) {
    return isoptype(p, OP_DIV) && ast_ChildGet(p, 1)->type != NODE_NUMBER;
}

/*Fluxion: pairs of terms factor_addition looked at and found nothing to take out. most of the pairs it sees (82 to 95% in the slow integrals) are ones it saw a pass ago, and the gcd on them was half the run time*/
#ifdef __TICE__
#define PAIR_MEMO 256 /*2 KB of the CE's static memory*/
#else
#define PAIR_MEMO 2048 /*32 KB on a 64 bit long, the test file's engine time drops 20% from 256 and 8192 only adds 3% more*/
#endif
#define PAIR_TERMS 32 /*terms of a sum past this just skip the memo*/
#define SIG_TERMS_MIN 48 /*past this a sum of monomials gets a signature per term, K!/(K+12)! made 4700 terms and 11M pairs*/
#define SIG_TERMS_MAX 20000
static struct { unsigned long one, two; } pair_memo[PAIR_MEMO];
static unsigned pair_memo_epoch;

static unsigned pair_slot(unsigned long one, unsigned long two) {
    return (unsigned)((one ^ (two >> 7)) % PAIR_MEMO);
}

static bool pair_known(unsigned long one, unsigned long two) {
    unsigned s = pair_slot(one, two);

    if(pair_memo_epoch != sym_epoch) { /*declared names changed, gm_letter reads them*/
        memset(pair_memo, 0, sizeof pair_memo);
        pair_memo_epoch = sym_epoch;
    }
    return pair_memo[s].one == one && pair_memo[s].two == two;
}

static void pair_note(unsigned long one, unsigned long two) {
    unsigned s = pair_slot(one, two);

    if(pcas_cancelled) /*what gcd gave is thrown away with the rest*/
        return;
    pair_memo[s].one = one;
    pair_memo[s].two = two;
}

bool factor_addition(pcas_ast_t *e, unsigned char flags) {
    pcas_ast_t *child;
    bool changed = false;

    /*Fluxion: cancelled, the simplifies below do nothing, and pairing up terms
    that aren't simplified any more grows them (took longer than finishing)*/
    if(pcas_cancelled || e == NULL || e->type != NODE_OPERATOR) /*Fluxion: flag first, e can be NULL under oom*/
        return false;

    for(child = ast_ChildGet(e, 0); child != NULL; child = child->next) {
        /*Fluxion: only as far as factor_polynomial goes, sin(X^2+2X) is still sin(X(X+2))*/
        bool reached = isoptype(e, OP_DIV) || isoptype(e, OP_MULT) || (isoptype(e, OP_POW) && child == ast_ChildGet(e, 0));

        changed |= factor_addition(child, reached ? flags : flags & ~FAC_POLYNOMIAL);
    }

    if((flags & FAC_POLYNOMIAL) && isoptype(e, OP_ADD) && ast_ChildLength(e) > 2 && factor_take_common(e)) {
        /*Fluxion: whats left can still be two pairs, Z(XY+X+Y+1)*/
        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
            factor_take_pairs(child);
        simplify(e, SIMP_COMMUTATIVE);
        return true;
    }
    if((flags & FAC_POLYNOMIAL) && factor_take_pairs(e))
        return true;

    /*Fluxion: a sum in one letter there is poly_factor's, pairing up its terms only nests it (X^2+X+1 -> 1+X(1+X))*/
    if(isoptype(e, OP_ADD) && !((flags & FAC_POLYNOMIAL) && factor_one_letter_poly(e))) {
        unsigned i, j;
        pcas_ast_t *g;

        /*Fluxion: like terms only (simplify's pass) wants a/g and b/g both numbers, so a and
        b need the same letters. checking that first skips the gcd, and the whole simplify
        the gcd does on its answer, for most pairs. 16 terms took 118ms on the PC*/
        bool like_only = !(flags & FAC_SIMPLE_ADDITION_NONEVALUATEABLE);
        unsigned long h1[PAIR_TERMS], h2[PAIR_TERMS], key1 = 0, key2 = 0;
        unsigned terms = ast_ChildLength(e);
        bool memo = terms <= PAIR_TERMS; /*off once the sum changes, the indexes move*/
        unsigned long *sig = NULL; /*a big sum of monomials, one number per term that two like ones share. 0 is not a monomial*/
        unsigned nsig = terms; /*terms now*/
        pcas_ast_t *a_next = NULL;
        bool dirty = true, altered = false; /*a_next is the next a while the sum hasn't changed*/

        for(i = 0; memo && i < terms; i++) {
            h1[i] = ast_Hash(ast_ChildGet(e, i), 2166136261UL);
            h2[i] = ast_Hash(ast_ChildGet(e, i), 0x9747b28cUL);
        }
        if(like_only && terms > SIG_TERMS_MIN && terms <= SIG_TERMS_MAX && (sig = pcas_malloc(terms * sizeof *sig)) != NULL)
            for(g = ast_ChildGet(e, 0), i = 0; g != NULL; g = g->next, i++)
                sig[i] = factor_mono_sig(g);

        for(i = 0; i < nsig && !pcas_check(); i++) {
            pcas_ast_t *a = dirty ? ast_ChildGet(e, i) : a_next, *b;
            unsigned long amask = like_only ? factor_letters(a) : 0;
            gm_t ma, mb;
            bool a_mono = like_only && factor_gm_read(a, &ma);

            altered = false;

            /*by pointer, the sum only changes right before a break*/
            for(j = i + 1, b = a->next; b != NULL && !pcas_check(); j++, b = b->next) {
                if(sig != NULL && sig[i] != 0 && sig[j] != 0 && sig[i] != sig[j])
                    continue;

                if(like_only && factor_letters(b) != amask)
                    continue;

                /*two monomials only collect when every letter has the same power (a/g and b/g are both numbers then), K^2 and K^3 don't*/
                if(a_mono && factor_gm_read(b, &mb) && !factor_gm_same_letters(&ma, &mb))
                    continue;

                if(memo) {
                    key1 = h1[i] * 1000003UL ^ h1[j];
                    key2 = ((h2[i] * 1000033UL ^ h2[j]) + (flags & (FAC_SIMPLE_ADDITION_EVALUATEABLE | FAC_SIMPLE_ADDITION_NONEVALUATEABLE)) * 2654435761UL) | 1; /*never 0, that's an empty slot*/
                    if(pair_known(key1, key2))
                        continue;
                }

                g = gcd_same_bottom(a, b);
                if(g == NULL)
                    g = gcd(a, b);

                if(g == NULL) /*Fluxion: oom*/
                    break;

                if(!is_ast_int(g, 1)) {
                    bool can_factor;
                    pcas_ast_t *append, *first, *second;
                    mp_rat fv, sv;
                    bool both;

                    first = ast_MakeBinary(OP_DIV,
                                            ast_Copy(a),
                                            ast_Copy(g)
                                        );
                    second = ast_MakeBinary(OP_DIV,
                                            ast_Copy(b),
                                            ast_Copy(g)
                                        );

                    append = ast_MakeBinary(OP_MULT,
                                    ast_Copy(g),
                                    ast_MakeBinary(OP_ADD,
                                        first,
                                        second
                                    )
                                );
                    if(append == NULL || pcas_cancelled) { /*Fluxion: oom, a failed add freed first and second with it*/
                        ast_Cleanup(append);
                        ast_Cleanup(g);
                        break;
                    }

                    simplify(first, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
                    /*Fluxion: a -10/7 stays a tree, it counts as a number too. (3A)/B_(10A)/(7B) never collected*/
                    fv = first == NULL ? NULL : pow_value(first);
                    both = fv != NULL || !like_only; /*like terms only factors two numbers, a first that isn't one settles it*/
                    if(both)
                        simplify(second, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);

                    if(first == NULL || (both && second == NULL)) { /*Fluxion: oom*/
                        num_Cleanup(fv);
                        ast_Cleanup(append);
                        ast_Cleanup(g);
                        break;
                    }

                    sv = both ? pow_value(second) : NULL;
                    if(fv != NULL && sv != NULL)
                        can_factor = flags & FAC_SIMPLE_ADDITION_EVALUATEABLE;
                    else
                        can_factor = flags & FAC_SIMPLE_ADDITION_NONEVALUATEABLE;
                    num_Cleanup(fv);
                    num_Cleanup(sv);

                    /*Fluxion: g that leaves a fraction on a letter stays in the sum, (X_3) in 2X^2+4X_30. solve read the 3 as a zero of that bottom*/
                    if(can_factor && !isoptype(a, OP_DIV) && !isoptype(b, OP_DIV) && (letter_div(first) || letter_div(second)))
                        can_factor = false;

                    if(can_factor) {
                        simplify(append, SIMP_NORMALIZE | SIMP_RATIONAL | SIMP_EVAL);
                        ast_ChildAppend(e, append);

                        ast_Cleanup(ast_ChildRemove(e, a));
                        ast_Cleanup(ast_ChildRemove(e, b));

                        ast_Cleanup(g);

                        if(sig != NULL) { /*the same moves on the numbers, a and b out and the new term last (append is that term)*/
                            memmove(sig + j, sig + j + 1, (nsig - j - 1) * sizeof *sig);
                            memmove(sig + i, sig + i + 1, (nsig - i - 2) * sizeof *sig);
                            sig[nsig - 2] = factor_mono_sig(append);
                        }
                        nsig--;
                        altered = dirty = true;
                        changed = true;
                        memo = false;
                        break;
                    } else {
                        ast_Cleanup(append);
                        ast_Cleanup(g);
                        if(memo)
                            pair_note(key1, key2);
                    }

                } else {
                    ast_Cleanup(g);
                    if(memo)
                        pair_note(key1, key2);
                }

            }
            if(!altered) { /*a is still there, the next one is the one after it*/
                dirty = false;
                a_next = a->next;
            }
        }
        free(sig);
    }

    /*Take care of add nodes with one child*/
    simplify(e, SIMP_COMMUTATIVE);

    return changed;
}
