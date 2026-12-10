#include "shared.h"

/*Handles gcd for AB, BC gcd = B*/
static pcas_ast_t *gcd_mult(pcas_ast_t *mult, pcas_ast_t *b) {
    unsigned i;
    pcas_ast_t *current_gcd, *copy;
    bool settled = false; /*copy has been through the simplify below*/

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return NULL;

    copy = ast_Copy(b);

    current_gcd = ast_MakeOperator(OP_MULT);

    for(i = 0; i < ast_ChildLength(mult); i++) {
        pcas_ast_t *inner_gcd;
        pcas_ast_t *child = ast_ChildGet(mult, i);

        inner_gcd = gcd(child, copy);

        ast_ChildAppend(current_gcd, inner_gcd);

        if(settled && inner_gcd != NULL && is_ast_int(inner_gcd, 1)) /*dividing by 1 would put it back the same*/
            continue;
        replace_node(copy, ast_MakeBinary(OP_DIV, ast_Detach(copy), ast_Copy(inner_gcd)));

        simplify(copy, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
        settled = true;
    }

    ast_Cleanup(copy);

    return current_gcd;
}

/*Handles gcd for A + AB, A gcd = A*/
pcas_ast_t *factor_gcd_add(pcas_ast_t *add, pcas_ast_t *b) {
    unsigned i;
    pcas_ast_t *current_gcd;

    current_gcd = gcd(ast_ChildGet(add, 0), b);

    for(i = 1; i < ast_ChildLength(add); i++) {
        pcas_ast_t *temp_gcd, *child;

        child = ast_ChildGet(add, i);
        temp_gcd = gcd(current_gcd, child);

        ast_Cleanup(current_gcd);
        current_gcd = temp_gcd;
    }

    return current_gcd;
}

static pcas_ast_t *gcd_div(pcas_ast_t *div, pcas_ast_t *b) {
    pcas_ast_t *num1, *num2, *den1, *den2, *num_g, *den_g;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return NULL;

    num1 = ast_ChildGet(div, 0);
    den1 = ast_ChildGet(div, 1);

    if(isoptype(b, OP_DIV)) {
        num2 = ast_ChildGet(b, 0);
        den2 = ast_ChildGet(b, 1);
    }
    else {
        num2 = b;
        den2 = ast_MakeNumber(num_FromInt(1));
    }

    num_g = gcd(num1, num2);
    den_g = gcd(den1, den2);

    if(!isoptype(b, OP_DIV))
        ast_Cleanup(den2);

    return ast_MakeBinary(OP_DIV, num_g, den_g);
}

/*Fluxion: a power or a coefficient as a fraction, or NULL. 3^(1/2) keeps its power as a div of two
numbers, not a number node, so sqrt(3) and 3^(3/2) never got a gcd*/
mp_rat pow_value(pcas_ast_t *p) {
    pcas_ast_t *num, *den;
    mp_rat r;

    if(p->type == NODE_NUMBER)
        return num_Copy(p->op.num);

    if(!isoptype(p, OP_DIV))
        return NULL;

    num = ast_ChildGet(p, 0);
    den = ast_ChildGet(p, 1);

    if(num == NULL || den == NULL || num->type != NODE_NUMBER || den->type != NODE_NUMBER
        || mp_rat_compare_zero(den->op.num) == 0)
        return NULL;

    r = num_FromInt(0);
    if(r != NULL)
        mp_rat_div(num->op.num, den->op.num, r);
    return r;
}

/*gcd of both bases, raised to smallest power*/
static pcas_ast_t *gcd_pow(pcas_ast_t *pow, pcas_ast_t *b) {
    pcas_ast_t *base1, *power1;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return NULL;

    base1 = ast_ChildGet(pow, 0);
    power1 = ast_ChildGet(pow, 1);

    if(pow == NULL || b == NULL || power1 == NULL) /*Fluxion: oom*/
        return NULL;

    /*We purposefully ignore A^X, A^Y and only yield when
    we can determine the numerical powers*/

    if(isoptype(b, OP_POW)) {
        pcas_ast_t *power2, *base2;
        mp_rat value1, value2;

        power1 = ast_ChildGet(pow, 1);
        base2 = ast_ChildGet(b, 0);
        power2 = ast_ChildGet(b, 1);

        if(base2 == NULL || power2 == NULL) /*Fluxion: oom*/
            return NULL;

        value1 = pow_value(power1); /*Fluxion: was number nodes only*/
        value2 = pow_value(power2);

        /*Fluxion: a/b powers only for the same base or two numbers. cbrt(1/2+sqrt(93)/18) and cbrt(-1/2+sqrt(93)/18)
        "shared" 1/2^(1/3), the 2^(1/3) left after dividing never went back in the root and compare() bounced forever*/
        if((!is_whole_node(power1) || !is_whole_node(power2)) && !ast_Compare(base1, base2)
            && (base1->type != NODE_NUMBER || base2->type != NODE_NUMBER)) {
            num_Cleanup(value1);
            num_Cleanup(value2);
            return ast_MakeNumber(num_FromInt(1));
        }

        if(value1 != NULL && value2 != NULL) {
            bool use_first;
            pcas_ast_t *current_gcd;

            use_first = mp_rat_compare(value1, value2) < 0;
            num_Cleanup(value1);
            num_Cleanup(value2);

            current_gcd = gcd(base1, base2);

            return ast_MakeBinary(OP_POW, current_gcd, use_first ? ast_Copy(power1) : ast_Copy(power2));
        }

        num_Cleanup(value1);
        num_Cleanup(value2);

    } else {
        /*Fluxion: a power >= 1 has a whole base in it, gcd(2^(3/2), -2) is 2. the atan in ln(-2+2i) needed that one*/
        mp_rat value1 = pow_value(power1);
        bool whole = value1 != NULL && mp_rat_compare_value(value1, 1, 1) >= 0;

        num_Cleanup(value1);
        if(whole && (ast_Compare(base1, b) || (base1->type == NODE_NUMBER && b->type == NODE_NUMBER)))
            return gcd(base1, b);
    }

    return ast_MakeNumber(num_FromInt(1));
}

/*Fluxion: tests go 7 deep at most. gcd(A, -(A)) with A = -cos(pi/2)-i went round gcd_mult and gcd_add
  till the stack ran out (csolve 3x^4+4), 1 just means nothing cancels*/
#define GCD_DEPTH_MAX 32

pcas_ast_t *gcd(pcas_ast_t *a, pcas_ast_t *b) {
    static int depth;
    pcas_ast_t *ret;

    if(depth >= GCD_DEPTH_MAX)
        return ast_MakeNumber(num_FromInt(1));
    depth++;
    ret = factor_gcd_body(a, b);
    depth--;
    return ret;
}

pcas_ast_t *factor_gcd_body(pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *ret = NULL;
    gm_t ga, gb;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return NULL;

    if(a == NULL || b == NULL) /*Fluxion: oom*/
        return NULL;

    if(ast_Compare(a, b))
        return ast_Copy(a);

    /*Fluxion: canonical form makes sqrt(2) mid sort and the copies in gcd_mult normalize back to 2^(1/2),
      gcd(sqrt(2), 2^(1/2)) came out 1 and -sqrt(2)-isqrt(2) went round forever*/
    if(isoptype(a, OP_ROOT) || isoptype(b, OP_ROOT)) {
        pcas_ast_t *pa = factor_root_as_pow(a), *pb = factor_root_as_pow(b);

        ret = gcd(pa, pb);
        ast_Cleanup(pa);
        ast_Cleanup(pb);
        return ret;
    }

    /*Fluxion: a fraction number goes through as its a over b, gcd(4X, 4/3) is 4*/
    if(a->type == NODE_NUMBER || b->type == NODE_NUMBER) {
        pcas_ast_t *sa = ast_SplitFraction(a), *sb = ast_SplitFraction(b);

        if(sa != NULL || sb != NULL) {
            ret = gcd(sa != NULL ? sa : a, sb != NULL ? sb : b);
            ast_Cleanup(sa);
            ast_Cleanup(sb);
            return ret;
        }
    }

    if(a->type == NODE_NUMBER && b->type == NODE_NUMBER) {
        if(mp_rat_is_integer(a->op.num) && mp_rat_is_integer(b->op.num)) {
            mp_rat gcd;
            gcd = num_FromInt(1);

            mp_int_gcd(&a->op.num->num, &b->op.num->num, &gcd->num);

            return ast_MakeNumber(gcd);
        }
    }

    if(factor_gm_read(a, &ga) && factor_gm_read(b, &gb)) /*Fluxion: monomials skip the recursion, see gm_gcd*/
        return factor_gm_gcd(&ga, &gb);

    if(isoptype(a, OP_MULT))
        ret = gcd_mult(a, b);
    else if(isoptype(b, OP_MULT))
        ret = gcd_mult(b, a);
    else if(isoptype(a, OP_ADD))
        ret = factor_gcd_add(a, b);
    else if(isoptype(b, OP_ADD))
        ret = factor_gcd_add(b, a);
    else if(isoptype(a, OP_DIV)) /*Fluxion: fractions before powers, gcd_pow can't see into one. sqrt(2)+sqrt(2)/7 never collected*/
        ret = gcd_div(a, b);
    else if(isoptype(b, OP_DIV))
        ret = gcd_div(b, a);
    else if(isoptype(a, OP_POW))
        ret = gcd_pow(a, b);
    else if(isoptype(b, OP_POW))
        ret = gcd_pow(b, a);

    if(ret != NULL) {
        /*Don't simplify identities*/
        simplify(ret, SIMP_ALL ^ SIMP_ID_ALL);
        return ret;
    }

    return ast_MakeNumber(num_FromInt(1));
}

/*Fluxion: which letters are in e, one bit each mod 32. two letters on one bit just
makes masks match more often, so different masks still means different letters*/
unsigned long factor_letters(pcas_ast_t *e) {
    unsigned long mask = 0;
    pcas_ast_t *child;

    if(e == NULL)
        return 0;
    if(e->type == NODE_SYMBOL)
        return 1UL << ((unsigned)e->op.symbol % 32);
    if(e->type == NODE_OPERATOR)
        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
            mask |= factor_letters(child);
    return mask;
}

long gcd_small(long a, long b) {
    if(a < 0) a = -a;
    if(b < 0) b = -b;
    while(b != 0) {
        long t = a % b;
        a = b;
        b = t;
    }
    return a;
}
