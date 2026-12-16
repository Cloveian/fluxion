#include "numval.h"
#include "engine/cas/cas.h"

#include <math.h>
#include <string.h>

/* what's left after approx: numbers, and simplify likes 5.01 as 501/100 in a
   DIV node, so the + * / of them too */
bool num_float(const pcas_ast_t *e, float *x) {
    const pcas_ast_t *k;
    float y;

    if(e == NULL) /*oom*/
        return false;
    if(e->type == NODE_NUMBER) {
        *x = approx_int(mp_rat_numer_ref(e->op.num)) / approx_int(mp_rat_denom_ref(e->op.num));
        return true;
    }
    if(!isoptype(e, OP_ADD) && !isoptype(e, OP_MULT) && !isoptype(e, OP_DIV))
        return false;
    for(k = e->op.operator.base; k != NULL; k = k->next) {
        if(!num_float(k, &y))
            return false;
        if(k == e->op.operator.base)
            *x = y;
        else
            *x = isoptype(e, OP_ADD) ? *x + y : isoptype(e, OP_MULT) ? *x * y : *x / y;
    }
    return true;
}

/* f at a decimal x, NAN when it isn't a plain number there. the engine has no
   floats so x goes in as a fraction over 65536, close enough for the test points
   ineq and range poke f at */
float num_at(pcas_ast_t *f, Symbol var, float x) {
    pcas_ast_t *e = ast_Copy(f), *sym = ast_MakeSymbol(var), *v;
    float y = NAN;

    if(fabsf(x) < 30000)
        v = ast_MakeNumber(num_FromFraction((mp_small)lroundf(x * 65536), 65536));
    else
        v = ast_MakeInt((mp_small)lroundf(x));
    substitute(e, sym, v);
    approx(e);
    simplify(e, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
    if(!num_float(e, &y) || !isfinite(y))
        y = NAN;

    ast_Cleanup(e);
    ast_Cleanup(sym);
    ast_Cleanup(v);
    return y;
}

/* through an exact fraction so it's approx_format and not a printf the CE doesn't have room for */
void num_text(double x, int digits, char *buf) {
    mp_rat r;
    mp_int n;
    double m;
    long chunk;
    int k, i;

    if(!isfinite(x)) {
        strcpy(buf, isnan(x) ? "nan" : x < 0 ? "-inf" : "inf");
        return;
    }
    r = num_FromInt(0);
    if(x != 0) {
        /* 3 chunks of 20 bits, 53 is all a double has (a float is done after the first 24) */
        n = mp_rat_numer_ref(r);
        m = frexp(x, &k);
        for(i = 0; i < 3; i++) {
            m = ldexp(m, 20);
            chunk = (long)m;
            m -= (double)chunk;
            mp_int_mul_pow2(n, 20, n);
            mp_int_add_value(n, chunk, n);
        }
        k -= 60;
        if(k >= 0)
            mp_int_mul_pow2(mp_rat_numer_ref(r), k, mp_rat_numer_ref(r));
        else
            mp_int_mul_pow2(mp_rat_denom_ref(r), -k, mp_rat_denom_ref(r));
        mp_rat_reduce(r);
    }
    approx_format(r, digits, buf);
    num_Cleanup(r);
}

int int_text(char *buf, int v) {
    char rev[11];
    unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    int n = 0, len = 0;

    do
        rev[n++] = (char)('0' + u % 10);
    while((u /= 10) > 0);
    if(v < 0)
        buf[len++] = '-';
    while(n > 0)
        buf[len++] = rev[--n];
    buf[len] = '\0';
    return len;
}
