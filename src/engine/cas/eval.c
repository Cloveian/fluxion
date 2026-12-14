#include "cas.h"

#include <math.h>

#define PI_D 3.14159265358979323846

static pcas_ast_t *number_made(mp_rat q, bool rounded) {
    pcas_ast_t *n = ast_MakeNumber(q);

    if(n != NULL)
        n->op.number.approx = rounded;
    return n;
}

static bool eval_commutative(pcas_ast_t *e, unsigned short flags) {
    /*How many numbers were accumulated. If <= 1, nothing changed*/
    unsigned num_changed = false;
    mp_rat accumulator;
    bool rounded = false; /*one of the numbers was*/
    pcas_ast_t *made, *child, *next;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(!(flags & EVAL_COMMUTATIVE))
        return false;

    /*Fluxion: a sum whose only constant is one a/b is left alone. folding it made
    it the number a/b and returned false, normalize made that a/b again and returned
    true, forever and ever: X/2_1/2 hung simplify without SIMP_LIKE_TERMS*/
    /*:P*/
    {
        pcas_ast_t *child, *only = NULL;
        unsigned constants = 0, length = 0;
        bool is_add = optype(e) == OP_ADD;

        for(child = opbase(e); child != NULL; child = child->next) {
            length++;
            if(child->type == NODE_NUMBER
               || (is_add && isoptype(child, OP_DIV) && ast_ChildGet(child, 0)->type == NODE_NUMBER
                   && ast_ChildGet(child, 1)->type == NODE_NUMBER)) {
                constants++;
                only = child;
            }
        }
        if(is_add && constants == 1 && length > 1 && (only->type == NODE_OPERATOR
                              || (!mp_rat_is_integer(only->op.num) && !only->op.number.approx))) /*Fluxion: the a/b number keeps its place like a DIV did*/
            return false;

        /*no constant, or one in front that 0 / 1 and times 0 wouldn't touch: nothing for the accumulator to change*/
        if(length > 0 && (constants == 0
           || (constants == 1 && length > 1 && only == opbase(e) && only->type == NODE_NUMBER
               && !(is_add ? mp_rat_compare_zero(only->op.num) == 0 : mp_rat_compare_value(only->op.num, 1, 1) == 0 || mp_rat_compare_zero(only->op.num) == 0))))
            return false;
    }

    accumulator = num_FromInt(optype(e) == OP_MULT ? 1 : 0);

    if(accumulator == NULL) /*Fluxion: oom*/
        return false;

    for(child = opbase(e); child != NULL; child = next) {
        next = child->next; /*removing a child clears its next*/
        if(child->type == NODE_NUMBER) {
            rounded |= child->op.number.approx;
            if(optype(e) == OP_MULT)
                mp_rat_mul(accumulator, child->op.num, accumulator);
            else
                mp_rat_add(accumulator, child->op.num, accumulator);

            ast_Cleanup(ast_ChildRemove(e, child));
            num_changed++;
        } else if(isoptype(e, OP_ADD) && isoptype(child, OP_DIV)) {

            pcas_ast_t *c_num, *c_den;

            c_num = ast_ChildGet(child, 0);
            c_den = ast_ChildGet(child, 1);

            if(c_num->type == NODE_NUMBER && c_den->type == NODE_NUMBER) {
                mp_int a, b, c, d;
                mp_int first, second, num, den;

                /*a/b + c/d = (ad + bc)/(bd)*/

                a = &accumulator->num;
                b = &accumulator->den;

                /*Fluxion: the two numbers can be fractions themselves, (p/q)/(r/s) is ps/(qr).
                only the tops got read, so (13/9)/2 counted as 13/2 and (1+4/9)/2+1/9 was 119/18*/
                c = mp_int_alloc();
                mp_int_mul(&c_num->op.num->num, &c_den->op.num->den, c);

                d = mp_int_alloc();
                mp_int_mul(&c_den->op.num->num, &c_num->op.num->den, d);

                first = mp_int_alloc();
                mp_int_init(first);

                mp_int_mul(a, d, first);

                second = mp_int_alloc();
                mp_int_init(second);

                mp_int_mul(b, c, second);

                num = mp_int_alloc();
                mp_int_add(first, second, num);

                den = mp_int_alloc();
                mp_int_init(den);

                mp_int_mul(b, d, den);

                mp_int_copy(num, a);
                mp_int_copy(den, b);
                mp_rat_reduce(accumulator); /*ad + bc over bd isnt in lowest terms*/

                mp_int_free(first);
                mp_int_free(second);
                mp_int_free(num);
                mp_int_free(den);
                mp_int_free(c);
                mp_int_free(d);

                ast_Cleanup(ast_ChildRemove(e, child));
                num_changed++;
            }
        }
    }

    /*If all children nodes were numbers or if multiplied by -*/
    if(ast_ChildLength(e) == 0
        || (optype(e) == OP_MULT && mp_rat_compare_zero(accumulator) == 0)) {
        made = number_made(accumulator, rounded);
        replace_node(e, made);
        return true;
    }
    /*Do not append accumulator if multiplying by 1 or adding 0*/
    else if(!((optype(e) == OP_ADD && mp_rat_compare_zero(accumulator) == 0)
        || (optype(e) == OP_MULT && mp_rat_compare_value(accumulator, 1, 1) == 0))) {
        made = number_made(accumulator, rounded);
        ast_ChildInsert(e, made, 0);
    }
    else
        num_Cleanup(accumulator);

    return num_changed > 1;
}

static bool eval_div(pcas_ast_t *e, unsigned short flags);

/*Fluxion: n!/m! with n - m a whole number up to 12 is (m+1)...(n) or 1 over (n+1)...(m), e becomes that*/
static bool factorial_ratio(pcas_ast_t *e, pcas_ast_t *num, pcas_ast_t *den) {
    pcas_ast_t *diff = ast_MakeBinary(OP_ADD, ast_Copy(ast_ChildGet(num, 0)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(ast_ChildGet(den, 0)))), *prod, *low, *c;
    mp_small d;
    int i;

    if(diff == NULL)
        return false;
    simplify(diff, SIMP_ALL);
    if(diff->type != NODE_NUMBER || !mp_rat_is_integer(diff->op.num) || mp_int_to_int(mp_rat_numer_ref(diff->op.num), &d) != MP_OK
       || d > 12 || d < -12) {
        ast_Cleanup(diff);
        return false;
    }
    ast_Cleanup(diff);
    low = ast_Copy(d >= 0 ? ast_ChildGet(den, 0) : ast_ChildGet(num, 0));
    prod = ast_MakeOperator(OP_MULT);
    if(low == NULL || prod == NULL) { /*Fluxion: oom*/
        ast_Cleanup(low);
        ast_Cleanup(prod);
        return false;
    }
    for(i = 1; i <= (d >= 0 ? d : -d); i++) {
        c = ast_MakeBinary(OP_ADD, ast_Copy(low), ast_MakeInt(i));
        ast_ChildAppend(prod, c);
    }
    ast_Cleanup(low);
    if(ast_ChildLength(prod) == 0) {
        ast_Cleanup(prod);
        prod = ast_MakeInt(1);
    }
    replace_node(e, d >= 0 ? prod : ast_MakeBinary(OP_DIV, ast_MakeInt(1), prod));
    return true;
}

/*Fluxion: false when eval_div can't do anything to a/b, so the pair isn't copied to find out. every case there is here, flags left out*/
static bool pair_can_divide(pcas_ast_t *a, pcas_ast_t *b) {
    if(isoptype(a, OP_MULT) || isoptype(b, OP_MULT))
        return true;
    if(isoptype(a, OP_FACTORIAL) && isoptype(b, OP_FACTORIAL))
        return true;
    if(a->type == NODE_NUMBER && (mp_rat_compare_zero(a->op.num) == 0 || (b->type == NODE_NUMBER && mp_rat_is_integer(a->op.num) && mp_rat_is_integer(b->op.num))))
        return true;
    if(b->type == NODE_NUMBER && mp_rat_compare_value(b->op.num, 1, 1) == 0)
        return true;
    if(isoptype(a, OP_POW) && (isoptype(b, OP_POW) ? ast_Compare(ast_ChildGet(a, 0), ast_ChildGet(b, 0)) : ast_Compare(ast_ChildGet(a, 0), b)))
        return true;
    if(!isoptype(a, OP_POW) && isoptype(b, OP_POW) && ast_Compare(a, ast_ChildGet(b, 0)))
        return true;
    return ast_Compare(a, b) || (is_negative_for_sure(a) && is_negative_for_sure(b));
}

static bool eval_div_mult(pcas_ast_t *num, pcas_ast_t *den, unsigned short flags) {

    pcas_ast_t *temp_num, *temp_den, *temp_div;

    bool changed = false;
    bool div_changed = false;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(isoptype(num, OP_MULT)) {
        unsigned i = 0;

        for(i = 0; i < ast_ChildLength(num); i++) {

            temp_num = ast_ChildGet(num, i);

            if(isoptype(den, OP_MULT)) {
                unsigned j;

                for(j = 0; j < ast_ChildLength(den); j++) {
                    temp_den = ast_ChildGet(den, j);

                    if(!pair_can_divide(temp_num, temp_den))
                        continue;
                    temp_div = ast_MakeBinary(OP_DIV, ast_Copy(temp_num), ast_Copy(temp_den));

                    div_changed = eval_div(temp_div, flags);

                    if(div_changed) {
                        ast_Cleanup(ast_ChildRemoveIndex(num, i));
                        ast_Cleanup(ast_ChildRemoveIndex(den, j));

                        ast_ChildAppend(num, temp_div);

                        changed = true;

                        j--;
                        break;
                    } else {
                        ast_Cleanup(temp_div);
                    }

                }
            } else {
                temp_den = den;

                if(!pair_can_divide(temp_num, temp_den))
                    continue;
                temp_div = ast_MakeBinary(OP_DIV, ast_Copy(temp_num), ast_Copy(temp_den));

                div_changed = eval_div(temp_div, flags);

                if(div_changed) {
                    ast_Cleanup(ast_ChildRemoveIndex(num, i));
                    replace_node(den, ast_MakeNumber(num_FromInt(1)));

                    ast_ChildAppend(num, temp_div);

                    changed = true;
                } else {
                    ast_Cleanup(temp_div);
                }

            }
        }

    } else if(isoptype(den, OP_MULT)) {
        unsigned j;

        temp_num = num;

        for(j = 0; j < ast_ChildLength(den); j++) {
            temp_den = ast_ChildGet(den, j);

            if(!pair_can_divide(temp_num, temp_den))
                continue;
            temp_div = ast_MakeBinary(OP_DIV, ast_Copy(temp_num), ast_Copy(temp_den));

            div_changed = eval_div(temp_div, flags);

            if(div_changed) {

                replace_node(num, temp_div);
                ast_Cleanup(ast_ChildRemoveIndex(den, j));

                changed = true;

                j--;
                break;
            } else {
                ast_Cleanup(temp_div);
            }
        }

    }

    return changed;
}

static bool common_power(pcas_ast_t *a, pcas_ast_t *b, mp_small *i, mp_small *j);

#define PAIRS_MAX 8

/* the factorial in k! or (k!)^n, *n the power (NULL for 1). NULL when f is neither */
static pcas_ast_t *factorial_in(pcas_ast_t *f, pcas_ast_t **n) {
    *n = NULL;
    if(isoptype(f, OP_FACTORIAL))
        return f;
    if(isoptype(f, OP_POW) && isoptype(ast_ChildGet(f, 0), OP_FACTORIAL)) {
        *n = ast_ChildGet(f, 1);
        return ast_ChildGet(f, 0);
    }
    return NULL;
}

/* the factors of a product, or the one thing. how many (0 for too many) */
static int factors_of(pcas_ast_t *p, pcas_ast_t **out) {
    pcas_ast_t *c;
    int n = 0;

    if(!isoptype(p, OP_MULT)) {
        out[0] = p;
        return 1;
    }
    for(c = ast_ChildGet(p, 0); c != NULL; c = c->next) {
        if(n == PAIRS_MAX)
            return 0;
        out[n++] = c;
    }
    return n;
}

/* a product of these, or the one, or 1 */
static pcas_ast_t *product_of(pcas_ast_t **f, int n) {
    pcas_ast_t *p;
    int i;

    if(n == 0)
        return ast_MakeInt(1);
    if(n == 1)
        return f[0];
    p = ast_MakeOperator(OP_MULT);
    for(i = 0; i < n; i++)
        ast_ChildAppend(p, f[i]);
    return p;
}

/* ((k+1)!)^2 (2k)! / ((k!)^2 (2k+2)!) cancels the factorial pairs whose arguments are a few apart, (k+1)^2 / ((2k+1)(2k+2)). false when nothing pairs up */
static bool factorial_pairs(pcas_ast_t *e, pcas_ast_t *num, pcas_ast_t *den) {
    pcas_ast_t *tf[PAIRS_MAX], *df[PAIRS_MAX], *tn[PAIRS_MAX], *dn[PAIRS_MAX], *out[PAIRS_MAX], *rest[PAIRS_MAX], *a, *b, *ratio, *r;
    bool used[PAIRS_MAX] = { false };
    int nt = factors_of(num, tf), nd = factors_of(den, df), i, j, no = 0, nr = 0, found = 0;

    bool top_has = false, bottom_has = false;

    if(nt == 0 || nd == 0)
        return false;
    for(i = 0; i < nt; i++)
        top_has |= factorial_in(tf[i], &tn[i]) != NULL;
    for(j = 0; j < nd; j++)
        bottom_has |= factorial_in(df[j], &dn[j]) != NULL;
    if(!top_has || !bottom_has) /*most *dih*visions, nothing to copy*/
        return false;
    for(i = 0; i < nt; i++) {
        a = factorial_in(tf[i], &tn[i]);
        r = NULL;
        for(j = 0; a != NULL && r == NULL && j < nd; j++) {
            b = used[j] ? NULL : factorial_in(df[j], &dn[j]);
            if(b == NULL || (tn[i] == NULL) != (dn[j] == NULL) || (tn[i] != NULL && !ast_Compare(tn[i], dn[j])))
                continue;
            ratio = ast_MakeBinary(OP_DIV, ast_Copy(a), ast_Copy(b));
            if(factorial_ratio(ratio, ast_ChildGet(ratio, 0), ast_ChildGet(ratio, 1))) {
                r = tn[i] == NULL ? ratio : ast_MakeBinary(OP_POW, ratio, ast_Copy(tn[i]));
                used[j] = true;
                found++;
            } else {
                ast_Cleanup(ratio);
            }
        }
        out[no++] = r != NULL ? r : ast_Copy(tf[i]);
    }
    for(j = 0; j < nd; j++)
        if(!used[j])
            rest[nr++] = ast_Copy(df[j]);
    if(found == 0) {
        for(i = 0; i < no; i++)
            ast_Cleanup(out[i]);
        for(j = 0; j < nr; j++)
            ast_Cleanup(rest[j]);
        return false;
    }
    r = product_of(out, no);
    replace_node(e, nr == 0 ? r : ast_MakeBinary(OP_DIV, r, product_of(rest, nr)));
    return true;
}

static bool eval_div(pcas_ast_t *e, unsigned short flags) {
    pcas_ast_t *num, *den;

    bool changed = false;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(e == NULL) /*Fluxion: oom*/
        return false;

    num = ast_ChildGet(e, 0);
    den = ast_ChildGet(e, 1);

    if(num == NULL || den == NULL) /*Fluxion: oom*/
        return false;

    if(isoptype(num, OP_FACTORIAL) && isoptype(den, OP_FACTORIAL) && factorial_ratio(e, num, den)) /*Fluxion: (k+1)!/k! is k+1*/
        return true;

    if(factorial_pairs(e, num, den)) /*Fluxion: (2k+2)! k!^2 / ((k+1)!^2 (2k)!), a factorial over another one anywhere in the products*/
        return true;

    if(isoptype(num, OP_LOG) && isoptype(den, OP_LOG) && ast_Compare(ast_ChildGet(num, 0), ast_ChildGet(den, 0))) { /*Fluxion: ln(8)/ln(2) is 3, ln(4)/ln(8) is 2/3*/
        mp_small ci, cj;

        if(common_power(ast_ChildGet(num, 1), ast_ChildGet(den, 1), &ci, &cj)) {
            replace_node(e, ast_MakeBinary(OP_DIV, ast_MakeInt((int)ci), ast_MakeInt((int)cj)));
            return true;
        }
    }

    if(flags & EVAL_BASIC_IDENTITIES) {

        if(is_negative_for_sure(num) && is_negative_for_sure(den)) {
            pcas_ast_t *new_div;

            absolute_val(num);
            absolute_val(den);

            new_div = ast_MakeBinary(OP_DIV, ast_Copy(num), ast_Copy(den));

            eval_div(new_div, flags);
            replace_node(e, new_div);

            return true;
        }

        /*If numerator and denominator are equal, replace node with "1"*/
        if(ast_Compare(num, den)) {
            replace_node(e, ast_MakeNumber(num_FromInt(1)));
            return true;
        }

        if(num->type == NODE_NUMBER && mp_rat_compare_zero(num->op.num) == 0) {
            replace_node(e, ast_MakeNumber(num_FromInt(0)));
            return true;
        }

        if(den->type == NODE_NUMBER && mp_rat_compare_value(den->op.num, 1, 1) == 0) {
            replace_node(e, num);
            return true;
        }
    }

    if(!(flags & EVAL_DIVISION))
        return false;

    if(isoptype(num, OP_POW)) {
        pcas_ast_t *base1, *power1;

        base1 = ast_ChildGet(num, 0);
        power1 = ast_ChildGet(num, 1);

        if(isoptype(den, OP_POW)) {
            pcas_ast_t *base2, *power2;

            base2 = ast_ChildGet(den, 0);
            power2 = ast_ChildGet(den, 1);

            if(ast_Compare(base1, base2)) {
                /*Subtract powers*/
                replace_node(power1, ast_MakeBinary(OP_ADD,
                                                    ast_Copy(power1),
                                                    ast_MakeBinary(OP_MULT,
                                                                    ast_MakeNumber(num_FromInt(-1)),
                                                                    ast_Copy(power2))));
                replace_node(den, ast_MakeNumber(num_FromInt(1)));
                return true;
            }

        } else if(ast_Compare(base1, den)) {
            /*Subtract powers*/
            replace_node(power1, ast_MakeBinary(OP_ADD,
                                                ast_MakeNumber(num_FromInt(-1)),
                                                ast_Copy(power1)));
            replace_node(den, ast_MakeNumber(num_FromInt(1)));

            return true;
        }
    } else if(isoptype(den, OP_POW) && ast_Compare(num, ast_ChildGet(den, 0))) {
        /*Subtract powers*/
        pcas_ast_t *power2 = ast_ChildGet(den, 1);

        replace_node(power2, ast_MakeBinary(OP_ADD,
                                                ast_MakeNumber(num_FromInt(-1)),
                                                ast_Copy(power2)));
        replace_node(num, ast_MakeNumber(num_FromInt(1)));

        return true;
    }

    if(eval_div_mult(num, den, flags))
        return true;

    if(num->type != NODE_NUMBER || den->type != NODE_NUMBER)
        return false;

    /*Simplify fractions using GCD*/
    if(mp_rat_is_integer(num->op.num) && mp_rat_is_integer(den->op.num)) {
        mpz_t gcd;
        mp_int a = &num->op.num->num, b = &den->op.num->num;

        /*TODO: check for division by zero?*/

        mp_int_init(&gcd);
        mp_int_gcd(a, b, &gcd);

        if(mp_int_compare_value(&gcd, 1) != 0) {
            mp_int_div(a, &gcd, a, NULL);
            mp_int_div(b, &gcd, b, NULL);
            changed = true;
        }

        mp_int_clear(&gcd);
    }

    return changed; 
}

#define power_in_small_range(a, b) (mp_rat_compare_value((a)->op.num, -1, 1) == 0 || (mp_rat_compare_value((a)->op.num, 10, 1) <= 0 && mp_rat_compare_value((b)->op.num, 10, 1) <= 0))

/*Fluxion: 20 *dih*gits, half a line on the screen. uncapped, 7^150/11^250 is 127 *dih*gits over 261, and 2^1000000 a minute on the PC and never on the calc*/
#define POWER_FIT_BITS 64

/*Fluxion: bits of a times b, never past POWER_FIT_BITS but loose (10^15 is 50 bits, counts as 60). count_bits is 1 for 0, and a b too big for a long fails to_int*/
static bool power_fits(pcas_ast_t *a, pcas_ast_t *b) {
    mp_small n;

    return mp_int_to_int(&b->op.num->num, &n) == MP_OK && n <= POWER_FIT_BITS / (mp_small)mp_int_count_bits(&a->op.num->num);
}

/*Fluxion: a fraction to a power. a whole one is worked out when it's small, a root of it comes apart over the top and the bottom,
  (4/3)^(1/4) is 4^(1/4)/3^(1/4)*/
static bool rational_power(pcas_ast_t *e, pcas_ast_t *a, pcas_ast_t *b, unsigned short flags) {
    mp_small n, p, q, bits;
    pcas_ast_t *top, *bottom;

    if(a->type != NODE_NUMBER || is_approx(a) || mp_rat_is_integer(a->op.num))
        return false;
    mp_rat_reduce(a->op.num);

    if(is_whole_node(b)) {
        mp_rat r;

        bits = (mp_small)mp_int_count_bits(&a->op.num->num);
        if((mp_small)mp_int_count_bits(&a->op.num->den) > bits)
            bits = (mp_small)mp_int_count_bits(&a->op.num->den);
        if(mp_rat_compare_zero(b->op.num) <= 0 || mp_int_to_int(&b->op.num->num, &n) != MP_OK)
            return false;
        if(!(flags & EVAL_POWERS_FULL) && !(flags & EVAL_POWERS_SMALL && n <= 10 && bits <= 4)
           && !(flags & EVAL_POWERS_FIT && n <= POWER_FIT_BITS / bits))
            return false;
        r = num_FromInt(1);
        if(r == NULL || mp_rat_expt(a->op.num, n, r) != MP_OK) {
            num_Cleanup(r);
            return false;
        }
        replace_node(e, ast_MakeNumber(r));
        return true;
    }

    if(!(flags & EVAL_POWERS_SMALL || flags & EVAL_POWERS_FULL) || !fraction_ints(b, &p, &q) || q < 2
       || mp_rat_compare_zero(a->op.num) <= 0)
        return false;
    top = ast_MakeNumber(num_FromInt(1));
    bottom = ast_MakeNumber(num_FromInt(1));
    if(top == NULL || bottom == NULL) {
        ast_Cleanup(top);
        ast_Cleanup(bottom);
        return false;
    }
    mp_int_copy(&a->op.num->num, &top->op.num->num);
    mp_int_copy(&a->op.num->den, &bottom->op.num->num);
    replace_node(e, ast_MakeBinary(OP_DIV,
                        ast_MakeBinary(OP_POW, top, ast_Copy(b)),
                        ast_MakeBinary(OP_POW, bottom, ast_Copy(b))));
    return true;
}

/*Fluxion: trial *dih*vision for root factors stops here. past it a k-th power only comes out when its the whole leftover, sqrt(1031316053) = sqrt(1009^2*1013) stays (still right, just not as simple)*/
#define ROOT_MAX_FACTOR 1000

/*Fluxion: n^(1/k) where nothing came out, no k-th power or lower root in n. every pass asks about the sqrt(5) again. a one digit n only, k 0 is an empty slot*/
#define ROOT_STAY_SIZE 64
static struct { mp_small n, k; } root_stay[ROOT_STAY_SIZE];

static unsigned root_slot(mp_small n, mp_small k) {
    return (unsigned)(((unsigned long)n * 2654435761UL + (unsigned long)k) >> 4) % ROOT_STAY_SIZE;
}

static bool root_stays(mp_int n, mp_small k) {
    mp_small v;

    return mp_int_to_int(n, &v) == MP_OK && v > 0 && root_stay[root_slot(v, k)].n == v && root_stay[root_slot(v, k)].k == k;
}

static void root_stay_add(mp_int n, mp_small k) {
    mp_small v;

    if(mp_int_to_int(n, &v) == MP_OK && v > 0 && k > 0) {
        root_stay[root_slot(v, k)].n = v;
        root_stay[root_slot(v, k)].k = k;
    }
}

/*Fluxion: n^(1/k) with n = s^k * r, s > 1, becomes s * r^(1/k): sqrt(3780) = 6sqrt(105).
exponent is the 1/k node. returns false if there's no k-th power to take out.*/
/*rawr~~*/
static bool eval_root_factors(pcas_ast_t *e, mp_int n, mp_small k, pcas_ast_t *exponent) {
    mp_int r = mp_int_alloc(), s = mp_int_alloc(), q = mp_int_alloc(), left = mp_int_alloc(), pk = mp_int_alloc();
    mp_small p, rem;
    bool changed = false;
    int count, i;

    if(!pcas_cancelled && r != NULL && s != NULL && q != NULL && left != NULL && pk != NULL) { /*Fluxion: skip it all once cancelled, the answer's being thrown away*/
        mp_int_copy(n, r);
        mp_int_set_value(s, 1);
        mp_int_set_value(left, 1);

        for(p = 2; p <= ROOT_MAX_FACTOR; p += p == 2 ? 1 : 2) {
            /*Fluxion: once p^k > r no bigger prime has a k-th power in r, stop. pk stops growing past r so a big k cant blow it up*/
            mp_int_set_value(pk, p);
            for(i = 1; i < k && mp_int_compare(pk, r) <= 0; i++)
                mp_int_mul_value(pk, p, pk);
            if(mp_int_compare(pk, r) > 0)
                break;

            for(count = 0; mp_int_div_value(r, p, q, &rem) == MP_OK && rem == 0; count++)
                mp_int_copy(q, r);

            /*Fluxion: the leftover p's go in left, not back in r, so r is only the unfactored
            part. it shrinks, and the stop above kicks in early instead of dividing by every odd
            number up to 1000 on each root*/
            for(i = 0; i < count / k; i++)
                mp_int_mul_value(s, p, s);
            for(i = 0; i < count % k; i++)
                mp_int_mul_value(left, p, left);
        }

        /*Fluxion: whats left past the trial *dih*vision can still be a whole k-th power, sqrt(2*1009^2)*/
        if(mp_int_compare_value(r, 1) > 0 && mp_int_copy(r, q) == MP_OK && int_root(q, k)) {
            mp_int_mul(s, q, s);
            mp_int_set_value(r, 1);
        }

        if(mp_int_compare_value(s, 1) > 0) {
            mp_rat outside = num_FromInt(1), inside = num_FromInt(1);

            mp_int_copy(s, &outside->num);
            mp_int_mul(left, r, &inside->num);
            replace_node(e, ast_MakeBinary(OP_MULT,
                                ast_MakeNumber(outside),
                                ast_MakeBinary(OP_POW, ast_MakeNumber(inside), ast_Copy(exponent))
                            ));
            changed = true;
        }
    }

    if(r != NULL) mp_int_free(r);
    if(s != NULL) mp_int_free(s);
    if(q != NULL) mp_int_free(q);
    if(left != NULL) mp_int_free(left);
    if(pk != NULL) mp_int_free(pk);
    return changed;
}

/*Fluxion: n^(1/k) with n a d-th power for a d *dih*viding k, 4^(1/4) is 2^(1/2) and 1000^(1/6) sqrt(10). the biggest d first.
  kept out of eval_root_factors, its p/q caller wants s*r^(1/q) back with its own q*/
static bool eval_root_down(pcas_ast_t *e, mp_int n, mp_small k) {
    mp_rat base;
    mp_small d = mp_int_count_bits(n); /*a d-th power is over d bits. every divisor of 720720 would be ~30 s on the PC*/

    if(d > k - 1)
        d = k - 1;
    for(; d > 1; d--) {
        if(k % d != 0 || (base = num_FromInt(1)) == NULL)
            continue;
        if(mp_int_copy(n, &base->num) == MP_OK && int_root(&base->num, d)) {
            replace_node(e, ast_MakeBinary(OP_POW, ast_MakeNumber(base), ast_MakeFraction(1, k / d)));
            return true;
        }
        num_Cleanup(base);
    }
    return false;
}

/*Fluxion: a whole number node, and an even one*/
bool is_whole_node(pcas_ast_t *e) {
    return e->type == NODE_NUMBER && mp_rat_is_integer(e->op.num);
}

bool is_even_node(pcas_ast_t *e) {
    return is_whole_node(e) && mp_int_is_even(mp_rat_numer_ref(e->op.num));
}

/*Fluxion: a number above 0, an even power, or a product of those, so it can't be negative*/
static bool square_like(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type == NODE_NUMBER)
        return mp_rat_compare_zero(e->op.num) > 0;
    if(isoptype(e, OP_POW))
        return is_even_node(ast_ChildGet(e, 1));
    if(!isoptype(e, OP_MULT))
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!square_like(c))
            return false;
    return true;
}

/*Fluxion: the exponent 1/2, as a number or a DIV (4th roots stay as they are, 4root(X^2/(X+1)^2) reads better than the split)*/
static bool is_half(pcas_ast_t *b) {
    if(b->type == NODE_NUMBER)
        return mp_rat_compare_value(b->op.num, 1, 2) == 0;
    return isoptype(b, OP_DIV) && is_ast_int(ast_ChildGet(b, 0), 1) && is_ast_int(ast_ChildGet(b, 1), 2);
}

/*a whole number under 10^4 either way, so p^2 fits a 32 bit long*/
static bool small_whole(pcas_ast_t *e, mp_small *out) {
    mp_small den;

    if(e == NULL || e->type != NODE_NUMBER || mp_rat_to_ints(e->op.num, out, &den) != MP_OK || den != 1)
        return false;
    return *out > -10000 && *out < 10000;
}

/*t as q sqrt(n) with q and n whole, n above 1*/
static bool root_term(pcas_ast_t *t, mp_small *q, mp_small *n) {
    *q = 1;
    if(isoptype(t, OP_MULT) && ast_ChildGet(t, 2) == NULL) {
        if(!small_whole(ast_ChildGet(t, 0), q))
            return false;
        t = ast_ChildGet(t, 1);
    }
    return t != NULL && isoptype(t, OP_POW) && ast_ChildGet(t, 1) != NULL && is_half(ast_ChildGet(t, 1)) && small_whole(ast_ChildGet(t, 0), n) && *n > 1;
}

/*Fluxion: sqrt(p + q sqrt(n)) is sqrt(x) + sign(q) sqrt(y) when p^2 - q^2 n is a square d^2 and p + d is even, x = (p+d)/2 and y = (p-d)/2. sqrt(5+2sqrt(6)) is sqrt(3)+sqrt(2). false when it isn't one*/
static bool denest_sqrt(pcas_ast_t *e, pcas_ast_t *a) {
    pcas_ast_t *c0, *c1;
    mp_small p, q, n, pp, qq, d2, lo, hi, d;

    if(!isoptype(a, OP_ADD) || ast_ChildGet(a, 2) != NULL)
        return false;
    c0 = ast_ChildGet(a, 0);
    c1 = ast_ChildGet(a, 1);
    if(c0 == NULL || c1 == NULL)
        return false;
    if(small_whole(c1, &p) && !small_whole(c0, &p)) {
        c1 = c0;
        c0 = ast_ChildGet(a, 1);
    }
    if(!small_whole(c0, &p) || p <= 0 || !root_term(c1, &q, &n) || q == 0)
        return false;
    pp = p * p;
    qq = q * q;
    if(n > pp / qq) /*q^2 n past p^2, and keeps q^2 n under 10^8*/
        return false;
    d2 = pp - qq * n;
    lo = 0;
    hi = p;
    while(lo < hi) { /*d = floor(sqrt(d2)), d2 < p^2 so d < p*/
        d = (lo + hi + 1) / 2;
        if(d * d <= d2)
            lo = d;
        else
            hi = d - 1;
    }
    d = lo;
    if(d * d != d2 || (d + p) % 2 != 0)
        return false;
    replace_node(e, ast_MakeBinary(OP_ADD,
        ast_MakeBinary(OP_POW, ast_MakeInt((p + d) / 2), ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2))),
        ast_MakeBinary(OP_MULT, ast_MakeInt(q < 0 ? -1 : 1), ast_MakeBinary(OP_POW, ast_MakeInt((p - d) / 2), ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2))))));
    return true;
}

/*Fluxion: 1+1 as an exponent, XX makes X^(1+1) before it settles on 2*/
static bool number_sum(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type == NODE_NUMBER)
        return true;
    if(e->type != NODE_OPERATOR)
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!number_sum(c))
            return false;
    return true;
}

static bool pending_sum(pcas_ast_t *e) {
    return (isoptype(e, OP_ADD) || isoptype(e, OP_MULT)) && number_sum(e);
}

static bool eval_pow(pcas_ast_t *e, unsigned short flags) {
    /*a^b*/
    pcas_ast_t *a, *b;
    mp_small exp_p, exp_q; /*b as a fraction*/
    bool changed = false;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    a = ast_ChildGet(e, 0);
    b = ast_ChildGet(e, 1);

    if (!a || !b) {
        return false;
    }

    if(flags & EVAL_BASIC_IDENTITIES) {
        /*If a == 0*/
        if(is_ast_int(a, 0)) {
            /*If b != 0, e = 0. Fluxion: not a negative number, 0^-1 is 1/0*/
            if(!is_ast_int(b, 0) && !(b->type == NODE_NUMBER && mp_rat_compare_zero(b->op.num) < 0) && !is_negative_for_sure(b)) { /*Fluxion: -1/2 is a division until folded, 0^(-1/2) isn't 0 either*/
                replace_node(e, ast_MakeNumber(num_FromInt(0)));
                return true;
            }
        }

        /*b == 0*/
        else if(is_ast_int(b, 0)) {
            /*If a != 0, e = 1*/
            if(!is_ast_int(a, 0)) {
                replace_node(e, ast_MakeNumber(num_FromInt(1)));
                return true;
            }
        }

        /*a == 1*/
        else if(is_ast_int(a, 1)) {
            replace_node(e, a);
            return true;
        }

        /*b == 1*/
        else if(is_ast_int(b, 1)) {
            replace_node(e, a);
            return true;
        }

        /*Fluxion: abs(A)^even is A^even, for a real A. abs(3+4i)^2 is 25*/
        if(isoptype(a, OP_ABS) && is_even_node(b) && !has_symbol(ast_ChildGet(a, 0), SYM_IMAG)) {
            replace_node(e, ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(a, 0)), ast_Copy(b)));
            return true;
        }

        /*Fluxion: (X^2)^(1/2) is abs(X), an even B only keeps the sign if C is a whole number*/
        if(isoptype(a, OP_POW) && pending_sum(ast_ChildGet(a, 1)))
            return false; /*wait for the exponent to be a number*/
        if(isoptype(a, OP_POW) && is_even_node(ast_ChildGet(a, 1)) && !is_whole_node(b)) {
            replace_node(e, ast_MakeBinary(OP_POW,
                                            ast_MakeUnary(OP_ABS, ast_Copy(ast_ChildGet(a, 0))),
                                            ast_MakeBinary(OP_MULT,
                                                ast_Copy(ast_ChildGet(a, 1)),
                                                ast_Copy(b)
                                                )
                                            ));
            return true;
        }

        /*Fluxion: (A/B^2)^(1/2), B^2 never negative, is split so the two roots settle one at a time. sqrt(1/x^2 + 1) with its bottom put under one is sqrt(x^2+1)/abs(x)*/
        if(isoptype(a, OP_DIV) && is_half(b) && square_like(ast_ChildGet(a, 1))) {
            replace_node(e, ast_MakeBinary(OP_DIV,
                                            ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(a, 0)), ast_Copy(b)),
                                            ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(a, 1)), ast_Copy(b))));
            return true;
        }

        if(is_half(b) && denest_sqrt(e, a))
            return true;

        /*(A^B)^C = A^(BC)*/
        if(isoptype(a, OP_POW)) {
            replace_node(e, ast_MakeBinary(OP_POW,
                                            ast_Copy(ast_ChildGet(a, 0)),
                                            ast_MakeBinary(OP_MULT,
                                                ast_Copy(ast_ChildGet(a, 1)),
                                                ast_Copy(b)
                                                )
                                            ));
            return true;
        }

        /*A^(-B) = 1/(A^B) */
        if(is_negative_for_sure(b)) {
            absolute_val(b);
            replace_node(e, ast_MakeBinary(OP_DIV,
                                ast_MakeNumber(num_FromInt(1)),
                                ast_Copy(e)
                            ));
            return true;
        }
    }

    /*Evaluate a^b if a and b are integers*/
    if(a->type == NODE_NUMBER && b->type == NODE_NUMBER) {

        if(mp_rat_is_integer(a->op.num) && mp_rat_is_integer(b->op.num)
            && mp_rat_compare_zero(b->op.num) > 0) {

            if(flags & EVAL_POWERS_FULL ||
                (flags & EVAL_POWERS_SMALL && power_in_small_range(a, b))
                || (flags & EVAL_POWERS_FIT && power_fits(a, b))) { /*Fluxion*/
                mp_rat result;

                result = num_FromInt(1);

                /*Fluxion: out of memory left half a product in there*/
                if(result == NULL || mp_int_expt_full(&a->op.num->num, &b->op.num->num, &result->num) != MP_OK) {
                    num_Cleanup(result);
                    return false;
                }

                replace_node(e, ast_MakeNumber(result));

                return true;
            }

        }

    }
    /*Evaluate i^b if b is an integer*/
    else if((flags & EVAL_POWERS_SMALL || flags & EVAL_POWERS_FULL) && a->type == NODE_SYMBOL && a->op.symbol == SYM_IMAG && b->type == NODE_NUMBER) {
        if(mp_rat_is_integer(b->op.num) && mp_rat_compare_zero(b->op.num) > 0) {
            mp_small remainder;

            mp_int_mod_value(&b->op.num->num, 4, &remainder);

            if(remainder == 0) {
                replace_node(e, ast_MakeNumber(num_FromInt(1)));
            } else if(remainder == 1) {
                replace_node(e, ast_MakeSymbol(SYM_IMAG));
            } else if(remainder == 2) {
                replace_node(e, ast_MakeNumber(num_FromInt(-1)));                
            } else if(remainder == 3) {
                replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeNumber(num_FromInt(-1)), ast_MakeSymbol(SYM_IMAG)));
            }

            return true;
        }
    }

    if(rational_power(e, a, b, flags))
        return true;

    /*Do roots*/
    if((flags & EVAL_POWERS_SMALL || flags & EVAL_POWERS_FULL) && a->type == NODE_NUMBER && fraction_ints(b, &exp_p, &exp_q) && exp_q > 1 && exp_p == 1) {
        /*a root of b*/
        pcas_ast_t *temp = b;
        mp_small small = exp_q;

        if(mp_rat_is_integer(a->op.num) && mp_rat_compare_zero(a->op.num) > 0 && !root_stays(&a->op.num->num, small)) {
            mp_int answer, check;
            /*Set answer = small root of a*/
            answer = mp_int_alloc();
            mp_int_init(answer);

            /*Fluxion: q past the bit count means the root is 1, not whole. skips a q-th power per newton step*/
            if(small <= mp_int_count_bits(&a->op.num->num) || mp_int_compare_value(&a->op.num->num, 1) <= 0)
                mp_int_root(&a->op.num->num, small, answer);

            /*Check if answer ^ small == a*/
            check = mp_int_alloc();
            mp_int_init(check);

            mp_int_expt(answer, small, check);

            if(mp_int_compare(check, &a->op.num->num) == 0) {
                /*Then this was successful*/
                mp_rat ret = num_FromInt(1);
                mp_int_copy(answer, &ret->num);

                replace_node(e, ast_MakeNumber(ret));

                changed = true;
            } else {
                /*Fluxion: not a perfect power, but maybe part of it is (trial division only to 1000, too slow otherwise)*/
                changed = eval_root_factors(e, &a->op.num->num, small, temp) || eval_root_down(e, &a->op.num->num, small);
                if(!changed && !pcas_cancelled)
                    root_stay_add(&a->op.num->num, small);
            }

            mp_int_free(check);
            mp_int_free(answer);

        }
    }
    /*Fluxion: p/q over 1 goes through the root too, 27^(2/3) = 3^2 and 12^(3/2) = 2^3*3^(3/2).
    lowest terms only. the r^(p/q) left over has no q-th powers in it so it stops there*/
    else if((flags & EVAL_POWERS_SMALL || flags & EVAL_POWERS_FULL) && a->type == NODE_NUMBER && fraction_ints(b, &exp_p, &exp_q)) {
        pcas_ast_t *tmp;
        mp_small p = exp_p, q = exp_q;
        mp_int answer, check;

        if(!mp_rat_is_integer(a->op.num) || mp_rat_compare_zero(a->op.num) <= 0
           || p <= 1 || q <= 1 || root_stays(&a->op.num->num, q))
            return false;

        answer = mp_int_alloc();
        check = mp_int_alloc();

        if(q <= mp_int_count_bits(&a->op.num->num) || mp_int_compare_value(&a->op.num->num, 1) <= 0)
            mp_int_root(&a->op.num->num, q, answer);
        mp_int_expt(answer, q, check);

        if(mp_int_compare(check, &a->op.num->num) == 0) {
            /*Fluxion: root^p as a power, the integer case above decides if it's small enough to work out*/
            mp_rat ret = num_FromInt(1);

            mp_int_copy(answer, &ret->num);
            replace_node(e, ast_MakeBinary(OP_POW, ast_MakeNumber(ret), ast_MakeNumber(num_FromInt(p))));
            changed = true;
        } else {
            tmp = ast_MakeBinary(OP_POW, ast_Copy(a), ast_MakeFraction(1, q));

            /*Fluxion: tmp is s * r^(1/q) now, raise both halves to p*/
            if(tmp != NULL && eval_root_factors(tmp, &a->op.num->num, q, ast_ChildGet(tmp, 1))) {
                pcas_ast_t *r = ast_ChildGet(ast_ChildGet(tmp, 1), 0), *rest;

                /*Fluxion: r^(p/q) with p > q comes apart here and not in canonical form,
                that one leaves 8*(3*sqrt(3)) nested and it prints as 83sqrt(3)*/
                if(p > q)
                    rest = ast_MakeBinary(OP_MULT,
                                ast_MakeBinary(OP_POW, ast_Copy(r), ast_MakeNumber(num_FromInt(p / q))),
                                ast_MakeBinary(OP_POW, ast_Copy(r), ast_MakeFraction(p % q, q)));
                else
                    rest = ast_MakeBinary(OP_POW, ast_Copy(r), ast_Copy(b));

                replace_node(e, ast_MakeBinary(OP_MULT,
                                    ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(tmp, 0)), ast_MakeNumber(num_FromInt(p))),
                                    rest
                                ));
                changed = true;
            } else if(tmp != NULL && eval_root_down(tmp, &a->op.num->num, q)) {
                /*Fluxion: tmp is base^(1/q') now, 8^(2/9) -> 2^(2/3). p and q' still coprime*/
                mp_small down_p, down_q;

                if(fraction_ints(ast_ChildGet(tmp, 1), &down_p, &down_q)) {
                    replace_node(e, ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(tmp, 0)), ast_MakeFraction(p, down_q)));
                    changed = true;
                }
            }

            ast_Cleanup(tmp);
        }

        mp_int_free(check);
        mp_int_free(answer);
    }

    return changed;
}

/*Fluxion: pi, e, and those or a number above 0 to a number's power (sqrt(2), e^2)*/
bool known_positive(pcas_ast_t *c) {
    pcas_ast_t *b, *p;

    if(c->type == NODE_NUMBER)
        return mp_rat_compare_zero(c->op.num) > 0;
    if(c->type == NODE_SYMBOL)
        return c->op.symbol == SYM_PI || c->op.symbol == SYM_EULER;
    if(isoptype(c, OP_DIV)) /*1/2 stays a/b after normalize*/
        return known_positive(ast_ChildGet(c, 0)) && known_positive(ast_ChildGet(c, 1));
    if(isoptype(c, OP_COSH)) /*Fluxion: over 0 for any real argument*/
        return !has_imaginary_node(ast_ChildGet(c, 0));
    if(!isoptype(c, OP_POW))
        return false;
    b = ast_ChildGet(c, 0);
    p = ast_ChildGet(c, 1);
    if(b == NULL || p == NULL) /*oom*/
        return false;
    if(b->type == NODE_SYMBOL && b->op.symbol == SYM_EULER && !has_imaginary_node(p)) /*Fluxion: e^(2x) is over 0 for any real exponent, abs(e^x) is e^x*/
        return true;
    if(b->type == NODE_NUMBER && mp_rat_compare_zero(b->op.num) > 0 && !has_imaginary_node(p)) /*Fluxion: 4^(k+1), a number over 0 to a real power*/
        return true;
    if(isoptype(p, OP_DIV) && ast_ChildGet(p, 0)->type == NODE_NUMBER) /*1/2 stays a/b after normalize*/
        p = ast_ChildGet(p, 1);
    if(p->type != NODE_NUMBER)
        return false;
    if(b->type == NODE_NUMBER)
        return mp_rat_compare_zero(b->op.num) > 0;
    return known_positive(b);
}

/*Fluxion: abs(-3ix) -> 3abs(x), known_positive ones out as they are. absolute_val only flips the first minus*/
static bool abs_product(pcas_ast_t *e, pcas_ast_t *a) {
    pcas_ast_t *out = ast_MakeOperator(OP_MULT), *c, *next;
    bool changed = false;

    if(out == NULL) /*oom*/
        return false;
    for(c = ast_ChildGet(a, 0); c != NULL; c = next) {
        next = c->next;
        if(c->type == NODE_SYMBOL && c->op.symbol == SYM_IMAG) {
            ast_Cleanup(ast_ChildRemove(a, c));
            changed = true;
        } else if(c->type == NODE_NUMBER || known_positive(c)) {
            if(c->type == NODE_NUMBER)
                mp_rat_abs(c->op.num, c->op.num);
            ast_ChildAppend(out, ast_ChildRemove(a, c));
            changed = true;
        }
    }
    if(!changed) {
        ast_Cleanup(out);
        return false;
    }
    if(ast_ChildLength(a) > 0)
        ast_ChildAppend(out, ast_MakeUnary(OP_ABS, ast_ChildRemove(e, a)));
    replace_node(e, out);
    return true;
}

/*asin(sin(2)) is pi - 2, acos(cos(4)) 2pi - 4, atan(tan(2)) 2 - pi: the angle moved into the inverse's own range. numbers only, a letter stays since asin(sin(X)) is X on part of the line*/
static bool eval_inverse_of_trig(pcas_ast_t *e) {
    pcas_ast_t *in = ast_ChildGet(e, 0), *a, *r;
    OperatorType op = optype(e);
    double v, k;

    if(!isoptype(in, op == OP_SIN_INV ? OP_SIN : op == OP_COS_INV ? OP_COS : OP_TAN) || !approx_double(a = ast_ChildGet(in, 0), &v))
        return false;
    if(op == OP_COS_INV)
        k = floor(v / (2 * PI_D) + 0.5); /*turns of 2pi*/
    else
        k = floor(v / PI_D + 0.5); /*half turns*/
    if(op == OP_TAN_INV && fabs(v / PI_D - k) > 0.5 - 1e-4) /*a pole (or too close to tell in a float), tan has no value there*/
        return false;
    if(k == 0 && (op == OP_TAN_INV || op == OP_SIN_INV || v >= 0)) { /*already in range*/
        r = ast_Copy(a);
    } else {
        r = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_MULT, ast_MakeInt((long)-k * (op == OP_COS_INV ? 2 : 1)), ast_MakeSymbol(SYM_PI)));
        if(op == OP_SIN_INV && (long)k % 2 != 0)
            r = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r);
        if(op == OP_COS_INV && v - 2 * PI_D * k < 0)
            r = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r);
    }
    if(r == NULL)
        return false;
    replace_node(e, r);
    return true;
}

/*ln(abs(sqrt(2)-1)) keeps its abs, without it the logs combine into one ln of a sum of fractions that gets rationalized*/
static int under_log;

/*a sum of numbers (pi, e, roots) far enough from 0 for a float to tell which side. 1e-4 is the CE's float with room*/
static bool number_sign_clear(pcas_ast_t *a, bool *negative) {
    double v;

    if(under_log > 0 || has_other_letter(a, (Symbol)0) || !approx_double(a, &v) || v != v /*nan*/ || fabs(v) < 1e-4)
        return false;
    *negative = v < 0;
    return true;
}

static bool eval_abs(pcas_ast_t *e, unsigned short flags) {
    bool changed = false, negative;
    pcas_ast_t *a = ast_ChildGet(e, 0);

    if(!(flags & EVAL_ABS))
        return false;
    if(isoptype(a, OP_MULT)) /*Fluxion*/
        return abs_product(e, a);
    if(known_positive(a) /*Fluxion: abs(sqrt(2)), a product's leftover once its powers settle*/
       || (isoptype(a, OP_POW) && is_even_node(ast_ChildGet(a, 1)) && !has_imaginary_node(a))) { /*abs(X^2) is X^2*/
        replace_node(e, a);
        return true;
    }
    if(isoptype(a, OP_DIV)) { /*Fluxion: abs(-3/x) -> 3/abs(x)*/
        pcas_ast_t *top = ast_ChildRemoveIndex(a, 0), *bottom = ast_ChildRemoveIndex(a, 0);

        replace_node(e, ast_MakeBinary(OP_DIV, ast_MakeUnary(OP_ABS, top), ast_MakeUnary(OP_ABS, bottom)));
        return true;
    }

    if(isoptype(a, OP_ADD) && number_sign_clear(a, &negative)) { /*Fluxion: abs(pi - 4) is 4 - pi*/
        if(negative)
            replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a)));
        else
            replace_node(e, a);
        return true;
    }

    changed = absolute_val(a) || a->type == NODE_NUMBER;

    if(changed)
        replace_node(e, a);

    return changed;
}

/*Fluxion: whole numbers a and b >= 2 that are both powers of one whole number, a = r^i and b = r^j (8 and 2, 4 and 8). log(a) / log(b) is i / j. false when they aren't, or are over 100000*/
static bool common_power(pcas_ast_t *a, pcas_ast_t *b, mp_small *i, mp_small *j) {
    mp_small av, bv, r, t;

    if(a->type != NODE_NUMBER || b->type != NODE_NUMBER || !mp_rat_is_integer(a->op.num) || !mp_rat_is_integer(b->op.num)
       || mp_int_to_int(mp_rat_numer_ref(a->op.num), &av) != MP_OK || mp_int_to_int(mp_rat_numer_ref(b->op.num), &bv) != MP_OK
       || av < 2 || bv < 2 || av > 100000L || bv > 100000L) /*t * r stays in 32 bits on the CE*/
        return false;
    for(r = 2; r * r <= (av > bv ? av : bv); r++) {
        for(t = r, *i = 1; t < av; t *= r)
            (*i)++;
        if(t != av)
            continue;
        for(t = r, *j = 1; t < bv; t *= r)
            (*j)++;
        if(t == bv)
            return true;
    }
    if(av == bv) {
        *i = *j = 1;
        return true;
    }
    return false;
}

/*e, or e to a number: positive for sure*/
static bool pure_e_power(pcas_ast_t *b) {
    if(b->type == NODE_SYMBOL)
        return b->op.symbol == SYM_EULER;
    return isoptype(b, OP_POW) && ast_ChildGet(b, 0)->type == NODE_SYMBOL && ast_ChildGet(b, 0)->op.symbol == SYM_EULER && ast_ChildGet(b, 1)->type == NODE_NUMBER;
}

static bool eval_log(pcas_ast_t *e, unsigned short flags) {
    pcas_ast_t *base, *val;
    mp_small ci, cj;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    base = ast_ChildGet(e, 0);
    val = ast_ChildGet(e, 1);

    if(base == NULL || val == NULL) /*Fluxion: oom*/
        return false;

    if(flags & EVAL_BASIC_IDENTITIES) {
        /*log(1) = 0*/
        if(is_ast_int(val, 1)) {
            replace_node(e, ast_MakeNumber(num_FromInt(0)));
            return true;
        }

        /*This is hardcoded here because we want this to happen before
        powers are evaluated*/
        /*log(A^B)=Blog(A)*/

        if(isoptype(val, OP_POW) && !pending_sum(ast_ChildGet(val, 1))) {
            pcas_ast_t *power_base, *power_exponent;

            power_base = ast_ChildGet(val, 0);
            power_exponent = ast_ChildGet(val, 1);

            /*Fluxion: ln(X^2) is real for a negative X too, 2ln(abs(X)). no abs when X is the base, that's over 0 already (logb(a^2,a) is 2)*/
            if(is_even_node(power_exponent) && !ast_Compare(base, power_base))
                power_base = ast_MakeUnary(OP_ABS, ast_Copy(power_base));
            else
                power_base = ast_Copy(power_base);

            replace_node(e, ast_MakeBinary(OP_MULT,
                                ast_Copy(power_exponent),
                                ast_MakeBinary(OP_LOG,
                                    ast_Copy(base),
                                    power_base
                                )
                            ));
            return true;

        }

        /*Fluxion: ln(1/2) is -ln(2), logb(1/8, 2) is -3. one over a whole number is the log of that number with a minus*/
        if(val->type == NODE_NUMBER && mp_rat_compare_zero(val->op.num) > 0 && mp_int_compare_value(mp_rat_numer_ref(val->op.num), 1) == 0 && !mp_rat_is_integer(val->op.num)) {
            mp_rat inv = num_Copy(val->op.num);

            if(inv != NULL && mp_rat_recip(inv, inv) == MP_OK) {
                replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_LOG, ast_Copy(base), ast_MakeNumber(inv))));
                return true;
            }
            num_Cleanup(inv);
        }

        /*Fluxion: ln(1/e) is -1, ln(sqrt(e)/e) is -1/2. a fraction over a power of e is a difference of logs, a positive bottom crosses no branch*/
        if(isoptype(val, OP_DIV) && base->type == NODE_SYMBOL && base->op.symbol == SYM_EULER && pure_e_power(ast_ChildGet(val, 1))) {
            pcas_ast_t *den = ast_ChildGet(val, 1); /*the log of e to k is k*/

            replace_node(e, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_LOG, ast_Copy(base), ast_Copy(ast_ChildGet(val, 0))),
                                           ast_MakeBinary(OP_MULT, ast_MakeInt(-1), den->type == NODE_SYMBOL ? ast_MakeInt(1) : ast_Copy(ast_ChildGet(den, 1)))));
            return true;
        }

        /*Fluxion: log(1000) = 3, logb(8,2) = 3, exact when it works out. walks
        base^k up to val so it's tiny k only, which is all anyone types*/
        if(base->type == NODE_NUMBER && val->type == NODE_NUMBER
           && mp_rat_is_integer(base->op.num) && mp_rat_is_integer(val->op.num)
           && mp_rat_compare_value(base->op.num, 1, 1) > 0 && mp_rat_compare_value(val->op.num, 1, 1) > 0) {
            mp_int pow = mp_int_alloc();
            int k;

            mp_int_copy(mp_rat_numer_ref(base->op.num), pow);
            for(k = 1; k < 64 && mp_int_compare(pow, mp_rat_numer_ref(val->op.num)) < 0; k++)
                mp_int_mul(pow, mp_rat_numer_ref(base->op.num), pow);
            if(mp_int_compare(pow, mp_rat_numer_ref(val->op.num)) == 0) {
                mp_int_free(pow);
                replace_node(e, ast_MakeNumber(num_FromInt(k)));
                return true;
            }
            mp_int_free(pow);
        }

        /*Fluxion: logb(2, 8) is 1/3, logb(4, 8) is 2/3*/
        if(common_power(val, base, &ci, &cj)) {
            replace_node(e, ast_MakeBinary(OP_DIV, ast_MakeInt((int)ci), ast_MakeInt((int)cj)));
            return true;
        }
    }

    /*Todo evaluate log constants*/

    return false;
}

#define factorial_in_small_range(a) (mp_rat_compare_value((a)->op.num, 10, 1) <= 0)

static bool eval_factorial(pcas_ast_t *e, unsigned short flags) {

    pcas_ast_t *a = ast_ChildGet(e, 0);

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(a->type == NODE_NUMBER) {

        if(flags & EVAL_BASIC_IDENTITIES) {
            /*0! = 1*/
            if(mp_rat_compare_zero(a->op.num) == 0) {
                replace_node(e, ast_MakeNumber(num_FromInt(1)));
                return true;
            }
        }

        if(mp_rat_is_integer(a->op.num) && mp_rat_compare_zero(a->op.num) > 0) {
            mp_rat accumulator;
            mp_int i;

            if(flags & EVAL_FACTORIAL_FULL
            || (flags & EVAL_FACTORIAL_SMALL && factorial_in_small_range(a))) {
                accumulator = num_FromInt(1);
                i = mp_int_alloc();
                mp_int_init_copy(i, &a->op.num->num);

                while(mp_int_compare_zero(i) != 0 && !pcas_check()) {
                    mp_rat_mul_int(accumulator, i, accumulator);
                    mp_int_sub_value(i, 1, i);
                }

                replace_node(e, ast_MakeNumber(accumulator));

                mp_int_free(i);

                return true;
            }

        }

    }

    return false;
}

/*Fluxion: both arguments as whole numbers, or false and the node stays as it is (gcd(X,6))*/
static bool int_args(pcas_ast_t *e, mp_int *a, mp_int *b) {
    pcas_ast_t *x = ast_ChildGet(e, 0), *y = x != NULL ? x->next : NULL;

    if(x == NULL || y == NULL || x->type != NODE_NUMBER || y->type != NODE_NUMBER
       || !mp_rat_is_integer(x->op.num) || !mp_rat_is_integer(y->op.num))
        return false;
    *a = mp_rat_numer_ref(x->op.num);
    *b = mp_rat_numer_ref(y->op.num);
    return true;
}

#define GCD_PARTS 16

/*a part that has to be irreducible for the gcd to be right: a letter, one letter up to degree 3, or a sum of numbers and number*letter. anything else (x^2 + x y + y^2) may still split*/
static bool gcd_base_ok(pcas_ast_t *b) {
    pcas_ast_t *t;
    Symbol s, only = SYM_INVALID;
    int letters = 0;

    if(b->type == NODE_SYMBOL)
        return true;
    for(s = SYM_A; s <= SYM_Z; s++) {
        if(has_symbol(b, s)) {
            only = s;
            letters++;
        }
    }
    if(letters == 1)
        return poly_degree(b, only, NULL) >= 0 && poly_degree(b, only, NULL) <= 3;
    if(!isoptype(b, OP_ADD))
        return false;
    for(t = ast_ChildGet(b, 0); t != NULL; t = t->next) {
        if(t->type == NODE_NUMBER || t->type == NODE_SYMBOL)
            continue;
        if(!isoptype(t, OP_MULT) || ast_ChildLength(t) != 2 || ast_ChildGet(t, 0)->type != NODE_NUMBER || ast_ChildGet(t, 1)->type != NODE_SYMBOL)
            return false;
    }
    return true;
}

/*a factored polynomial as an integer out front (kept under 32768 so lcm's product fits 32 bits) and base^exponent parts, false when it isn't that shape or has more than GCD_PARTS*/
static bool gcd_parts(pcas_ast_t *f, pcas_ast_t *base[], mp_small ex[], int *n, mp_small *c) {
    pcas_ast_t *t, *b;
    mp_small x, k;
    int i;

    *n = 0;
    *c = 1;
    for(t = isoptype(f, OP_MULT) ? ast_ChildGet(f, 0) : f; t != NULL; t = isoptype(f, OP_MULT) ? t->next : NULL) {
        b = t;
        x = 1;
        if(t->type == NODE_NUMBER) {
            if(!mp_rat_is_integer(t->op.num) || mp_int_to_int(mp_rat_numer_ref(t->op.num), &k) != MP_OK)
                return false;
            if(k < -32767 || k > 32767)
                return false;
            k = k < 0 ? -k : k;
            if(k != 0 && *c > 32767 / k)
                return false;
            *c *= k;
            continue;
        }
        if(isoptype(t, OP_POW) && ast_ChildGet(t, 1) != NULL && ast_ChildGet(t, 1)->type == NODE_NUMBER && mp_rat_is_integer(ast_ChildGet(t, 1)->op.num)
           && mp_int_to_int(mp_rat_numer_ref(ast_ChildGet(t, 1)->op.num), &x) == MP_OK && x > 0 && x < 64) {
            b = ast_ChildGet(t, 0);
        } else {
            x = 1;
        }
        for(i = 0; i < *n && !ast_Compare(base[i], b); i++);
        if(i < *n) {
            ex[i] += x;
        } else if(*n < GCD_PARTS) {
            base[*n] = b;
            ex[(*n)++] = x;
        } else {
            return false;
        }
    }
    return true;
}

static mp_small small_gcd(mp_small a, mp_small b) {
    while(b != 0) {
        mp_small t = a % b;
        a = b;
        b = t;
    }
    return a;
}

/*Fluxion: gcd and lcm of two polynomials through their factors, gcd(x^2-1, x^2-2x+1) is x-1. the lowest power of each shared factor for gcd, the highest of all of them for lcm*/
static bool eval_poly_gcd(pcas_ast_t *e) {
    pcas_ast_t *f[2], *ba[GCD_PARTS], *bb[GCD_PARTS], *res;
    mp_small ea[GCD_PARTS], eb[GCD_PARTS], ca, cb, c, x;
    int na, nb, i, j, k;
    bool ok = false, is_gcd = optype(e) == OP_GCD;

    f[0] = f[1] = NULL;
    for(k = 0; k < 2; k++) {
        f[k] = ast_Copy(ast_ChildGet(e, k));
        if(f[k] == NULL || f[k]->type == NODE_NUMBER || !has_other_letter(f[k], (Symbol)0))
            goto done;
        factor(f[k], FAC_ALL);
    }
    if(!gcd_parts(f[0], ba, ea, &na, &ca) || !gcd_parts(f[1], bb, eb, &nb, &cb))
        goto done;
    for(i = 0; i < na; i++)
        if(!gcd_base_ok(ba[i]))
            goto done;
    for(j = 0; j < nb; j++)
        if(!gcd_base_ok(bb[j]))
            goto done;
    c = small_gcd(ca, cb);
    if(!is_gcd)
        c = c == 0 ? 0 : ca / c * cb;
    res = ast_MakeOperator(OP_MULT);
    ast_ChildAppend(res, ast_MakeInt(c));
    for(i = 0; i < na; i++) {
        for(j = 0; j < nb && !ast_Compare(ba[i], bb[j]); j++);
        if(j < nb)
            x = (ea[i] < eb[j]) == is_gcd ? ea[i] : eb[j];
        else
            x = is_gcd ? 0 : ea[i];
        if(x > 0)
            ast_ChildAppend(res, x == 1 ? ast_Copy(ba[i]) : ast_MakeBinary(OP_POW, ast_Copy(ba[i]), ast_MakeInt(x)));
    }
    for(j = 0; j < nb && !is_gcd; j++) {
        for(i = 0; i < na && !ast_Compare(ba[i], bb[j]); i++);
        if(i == na)
            ast_ChildAppend(res, eb[j] == 1 ? ast_Copy(bb[j]) : ast_MakeBinary(OP_POW, ast_Copy(bb[j]), ast_MakeInt(eb[j])));
    }
    replace_node(e, res);
    ok = true;
done:
    ast_Cleanup(f[0]);
    ast_Cleanup(f[1]);
    return ok;
}

/*Fluxion: imath says MP_UNDEF for gcd(0,0), 0 is what everyone means. its lcm has the sign of a*b, hence the abs*/
static bool eval_gcd(pcas_ast_t *e) {
    mp_int a, b;
    mp_rat res;
    mp_result ok;

    if(!int_args(e, &a, &b))
        return eval_poly_gcd(e);
    if((res = num_FromInt(0)) == NULL)
        return false;

    if(mp_int_compare_zero(a) == 0 && mp_int_compare_zero(b) == 0)
        ok = MP_OK;
    else if(optype(e) == OP_GCD)
        ok = mp_int_gcd(a, b, mp_rat_numer_ref(res));
    else
        ok = mp_int_lcm(a, b, mp_rat_numer_ref(res));

    if(ok != MP_OK) {
        num_Cleanup(res);
        return false;
    }
    mp_int_abs(mp_rat_numer_ref(res), mp_rat_numer_ref(res));
    replace_node(e, ast_MakeNumber(res));
    return true;
}

/*Fluxion: nCr(n, 2) with a letter in n is n(n-1)/2, nPr(n, 3) is n(n-1)(n-2). r a whole number up to 6, 0 is 1*/
static bool eval_choose_symbolic(pcas_ast_t *e) {
    pcas_ast_t *n = ast_ChildGet(e, 0), *b = ast_ChildGet(e, 1), *prod;
    mp_small r, i, fact = 1;

    if(n == NULL || b == NULL || n->type == NODE_NUMBER || b->type != NODE_NUMBER || !mp_rat_is_integer(b->op.num)
       || mp_int_to_int(mp_rat_numer_ref(b->op.num), &r) != MP_OK || r < 0 || r > 6)
        return false;
    prod = ast_MakeOperator(OP_MULT);
    if(prod == NULL)
        return false;
    ast_ChildAppend(prod, ast_MakeInt(1));
    for(i = 0; i < r; i++) {
        ast_ChildAppend(prod, ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(-i)));
        fact *= i + 1;
    }
    if(optype(e) == OP_NCR && fact > 1)
        prod = ast_MakeBinary(OP_DIV, prod, ast_MakeInt(fact));
    replace_node(e, prod);
    return true;
}

/*Fluxion: n(n-1)...(n-r+1), divided down as it goes for nCr, so 50 choose 2 never builds 50!.
nCr walks the shorter side, 50 choose 48 is 2 steps too*/
static bool eval_choose(pcas_ast_t *e) {
    mp_int n, r, k = NULL, f = NULL;
    mp_rat res = NULL;
    mp_small steps, i;
    bool done = false;

    if(eval_choose_symbolic(e))
        return true;
    if(!int_args(e, &n, &r) || mp_int_compare_zero(r) < 0 || mp_int_compare(r, n) > 0)
        return false;

    k = mp_int_alloc();
    f = mp_int_alloc();
    res = num_FromInt(1);
    if(k == NULL || f == NULL || res == NULL)
        goto out;

    mp_int_sub(n, r, k);
    if(optype(e) == OP_NCR && mp_int_compare(k, r) < 0)
        done = mp_int_to_int(k, &steps) == MP_OK;
    else
        done = mp_int_to_int(r, &steps) == MP_OK;

    for(i = 0; done && i < steps; i++) {
        if(pcas_check()) {
            done = false;
            break;
        }
        mp_int_sub_value(n, i, f);
        mp_int_mul(mp_rat_numer_ref(res), f, mp_rat_numer_ref(res));
        if(optype(e) == OP_NCR)
            mp_int_div_value(mp_rat_numer_ref(res), i + 1, mp_rat_numer_ref(res), NULL);
    }

    if(done) {
        replace_node(e, ast_MakeNumber(res));
        res = NULL;
    }

out:
    if(k != NULL) mp_int_free(k);
    if(f != NULL) mp_int_free(f);
    if(res != NULL) num_Cleanup(res);
    return done;
}

/*Simplifies expressions like 5 + 5 to 10*/
bool eval(pcas_ast_t *e, unsigned short flags) {

    bool changed = false;
    pcas_ast_t *current;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;
    TRACE_TREE("eval", e);

    /*Get a head start to evaluate the identity ln(A^B)=Bln(A)
    before child power node is evaluated*/
    if(isoptype(e, OP_LOG))
        changed |= eval_log(e, flags);

    if(isoptype(e, OP_DIV)) {
        pcas_ast_t *top = ast_ChildGet(e, 0), *bottom = ast_ChildGet(e, 1);

        if(isoptype(top, OP_FACTORIAL) && isoptype(bottom, OP_FACTORIAL) && factorial_ratio(e, top, bottom)) /*9!/12! before the 9! is a number*/
            return true;
    }

    if(e->type != NODE_OPERATOR)
        return false;

    if(optype(e) == OP_LOG)
        under_log++;
    for(current = e->op.operator.base; current != NULL; current = current->next) {
        changed |= eval(current, flags);
    }
    if(optype(e) == OP_LOG)
        under_log--;

    if(is_op_commutative(optype(e))) {
        changed |= eval_commutative(e, flags);
    } else {

        /*Simplify pow, root, log, factorial*/
        switch(optype(e)) {
            case OP_DIV: changed |= eval_div(e, flags); break;
            case OP_POW: changed |= eval_pow(e, flags); break;
            case OP_INT: case OP_CEIL: case OP_ROUND: case OP_SIGN: case OP_MOD: case OP_MIN: case OP_MAX:
            case OP_CONJ: case OP_RE: case OP_IM: case OP_ARG: changed |= eval_function(e, flags); break; /*evalfn.c*/
            case OP_ABS: changed |= eval_abs(e, flags); break;
            case OP_SIN_INV: case OP_COS_INV: case OP_TAN_INV: changed |= (flags & EVAL_BASIC_IDENTITIES) && eval_inverse_of_trig(e); break;
            case OP_FACTORIAL: changed |= eval_factorial(e, flags); break;
            case OP_GCD: case OP_LCM: changed |= eval_gcd(e); break;
            case OP_NCR: case OP_NPR: changed |= eval_choose(e); break;
            default:
                break;
        }
    }

    return changed;
}

bool substitute(pcas_ast_t *e, pcas_ast_t *from, pcas_ast_t *to) {

    if(e == NULL) /*Fluxion: oom*/
        return false;
    if(ast_Compare(e, from)) {
        replace_node(e, ast_Copy(to));
        return true;
    }

    if(e->type == NODE_OPERATOR) {
        pcas_ast_t *child;
        bool changed = false;

        /*Fluxion: deriv(f, x, a) with x the letter going in has x bound in f, only the point is free*/
        if(optype(e) == OP_DERIV && ast_ChildLength(e) == 3 && ast_Compare(ast_ChildGet(e, 1), from))
            return substitute(ast_ChildGet(e, 2), from, to);

        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
            changed |= substitute(child, from, to);

        return changed;
    }

    return false;
}