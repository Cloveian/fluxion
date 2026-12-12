/*Fluxion: real roots of e = 0 by sign changes and a definite integral by Romberg, the last resorts when the exact ones give up. about 6 digits (approx is a float), double roots that only touch 0 are missed. not in upstream PineappleCAS.*/

#include <math.h>

#include "cas.h"

#define PTS_MAX 260 /*the grid below is 259 points*/
#define BISECT 40 /*halvings, a float runs out of digits long before*/

/*e with var = x as a number, false when it's not a real number there (a pole, a log of a negative, another letter)*/
bool number_at(pcas_ast_t *e, pcas_ast_t *var, double x, double *v) {
    mp_rat r = num_FromInt(0);
    pcas_ast_t *n;
    int k = 26;
    bool ok;

    if(r == NULL)
        return false;
    while(k > 0 && fabs(x) * (double)(1L << k) >= 1e9) /*the numerator has to fit a long*/
        k--;
    mp_rat_set_value(r, (mp_small)floor(x * (double)(1L << k) + 0.5), (mp_small)(1L << k));
    n = ast_MakeNumber(r);
    ok = n != NULL && float_at(e, var, n, v) && *v == *v && fabs(*v) < 1e30;
    ast_Cleanup(n);
    return ok;
}

/*r isn't one of the n roots yet and there's room*/
static bool new_root(double *out, int n, int max, double r) {
    int i;

    for(i = 0; i < n; i++)
        if(fabs(out[i] - r) < 1e-6 * (1 + fabs(r)))
            return false;
    return n < max;
}

int solve_numeric(pcas_ast_t *e, Symbol var, double *out, int max) {
    static double xs[PTS_MAX], fs[PTS_MAX]; /*static, 4 KB is too much stack for the calculator*/
    static bool ok[PTS_MAX];
    pcas_ast_t *x = ast_MakeSymbol(var);
    int n = 0, found = 0, i, j, defined = 0;

    if(x == NULL || max < 1)
        goto done;
    for(i = -3; i <= 3; i++) /*a wide look first, then every whole number to 100 and halves to 20*/
        if(i != 0)
            xs[n++] = i < 0 ? (i == -3 ? -1000 : i == -2 ? -500 : -200) : (i == 3 ? 1000 : i == 2 ? 500 : 200);
    for(i = -100; i <= 100; i++)
        xs[n++] = i;
    for(i = -40; i <= 40; i++)
        if(i % 2 != 0)
            xs[n++] = i / 2.0;
    for(i = 0; i < 6; i++) { /*a few between 0 and the first half, ln(x) = x - 2 has a root at 0.16*/
        static const double near0[6] = { 0.01, 0.03, 0.1, 0.2, 0.3, 0.4 };

        xs[n++] = near0[i];
        xs[n++] = -near0[i];
    }
    /*sort, the order the three loops left isn't incresing*/
    for(i = 1; i < n; i++) {
        double t = xs[i];

        for(j = i - 1; j >= 0 && xs[j] > t; j--)
            xs[j + 1] = xs[j];
        xs[j + 1] = t;
    }
    for(i = 0; i < n; i++) {
        if(pcas_check()) {
            found = -1;
            goto done;
        }
        ok[i] = number_at(e, x, xs[i], &fs[i]);
        defined += ok[i];
    }
    if(defined == 0) {
        found = -1;
        goto done;
    }
    for(i = 0, j = 0; i < n; i++) /*sin(x) - cos(pi/2 - x) is 0 for every x, the float dust in it isn't roots*/
        j += ok[i] && fabs(fs[i]) > 1e-4;
    if(j == 0) {
        found = -1;
        goto done;
    }
    for(i = 0; i < n && found < max; i++) {
        double lo = xs[i], hi, flo = fs[i], mid = lo, fm, root;

        if(!ok[i])
            continue;
        if(fs[i] == 0) {
            double side, other; /*e^x = 2^x is 0 minus 0 way out at -200, dust both sides isn't a root*/

            if(fabs(xs[i]) > 2 && number_at(e, x, xs[i] + 1, &side) && number_at(e, x, xs[i] - 1, &other) && fabs(side) < 1e-30 && fabs(other) < 1e-30)
                continue;
            if(new_root(out, found, max, xs[i]))
                out[found++] = xs[i];
            continue;
        }
        if(i + 1 >= n || !ok[i + 1] || (fs[i + 1] > 0) == (flo > 0) || fs[i + 1] == 0)
            continue;
        hi = xs[i + 1];
        for(j = 0; j < BISECT; j++) {
            mid = (lo + hi) / 2;
            if(!number_at(e, x, mid, &fm))
                break;
            if((fm > 0) == (flo > 0)) {
                lo = mid;
                flo = fm;
            } else {
                hi = mid;
            }
        }
        root = (lo + hi) / 2;
        /*a pole flips the sign too (tan, 1/x), there the value at the end is big, not small*/
        if(number_at(e, x, root, &fm) && fabs(fm) <= 1e-3 * (fabs(fs[i]) < fabs(fs[i + 1]) ? fabs(fs[i]) : fabs(fs[i + 1])) && new_root(out, found, max, root))
            out[found++] = root;
    }
done:
    ast_Cleanup(x);
    return found;
}

#define ROMBERG 10 /*levels, 2^9 intervals at most*/

/*f at t in [0, 1], x = a + (b - a) t for side 0. side 1 / -1 is x = a + (b - a) t^2 / b - (b - a) t^2 with the 2 (b - a) t weight, settles a 1/sqrt pole at that end*/
static bool sample_at(pcas_ast_t *f, pcas_ast_t *x, double a, double b, int side, double t, double *v) {
    if(side == 0)
        return number_at(f, x, a + (b - a) * t, v);
    if(!number_at(f, x, side > 0 ? a + (b - a) * t * t : b - (b - a) * t * t, v))
        return false;
    *v *= 2 * (b - a) * t;
    return true;
}

bool integral_numeric(pcas_ast_t *I, double *out) {
    static double r[ROMBERG][ROMBERG]; /*static too, stack*/
    double a, b, h, sum, v, p, e0, e1;
    pcas_ast_t *f, *x;
    int i, j, k, side = 0;
    bool ok_a, ok_b;

    if(!isoptype(I, OP_INTEGRAL) || ast_ChildLength(I) != 4)
        return false;
    f = ast_ChildGet(I, 0);
    x = ast_ChildGet(I, 1);
    if(!approx_float(ast_ChildGet(I, 2), &a) || !approx_float(ast_ChildGet(I, 3), &b))
        return false;
    if(has_operator(f, OP_INT) || has_operator(f, OP_CEIL) || has_operator(f, OP_ROUND) || has_operator(f, OP_SIGN)) /*jumps, Romberg would hand back a number that's off*/
        return false;
    if(a == b) {
        *out = 0;
        return true;
    }
    ok_a = number_at(f, x, a, &e0);
    ok_b = number_at(f, x, b, &e1);
    if(!ok_a && !ok_b) /*both ends bad, would need a split*/
        return false;
    if(!ok_a || !ok_b) /*an end that's a pole or a log of 0, so t^2 pulls it in*/
        side = ok_a ? -1 : 1;
    h = 1;
    if(side == 0) {
        sum = e0;
        v = e1;
    } else {
        /*t = 0 is the bad end, a line through the two next to it*/
        if(!sample_at(f, x, a, b, side, 1e-3, &e0) || !sample_at(f, x, a, b, side, 2e-3, &e1) || !sample_at(f, x, a, b, side, 1, &v))
            return false;
        sum = 2 * e0 - e1;
    }
    r[0][0] = h * (sum + v) / 2;
    for(i = 1; i < ROMBERG; i++) {
        if(pcas_check())
            return false;
        h /= 2;
        for(sum = 0, k = 1; k < (1 << i); k += 2) {
            if(!sample_at(f, x, a, b, side, k * h, &v))
                return false;
            sum += v;
        }
        r[i][0] = r[i - 1][0] / 2 + h * sum;
        for(j = 1, p = 1; j <= i; j++) {
            p *= 4;
            r[i][j] = (p * r[i][j - 1] - r[i - 1][j - 1]) / (p - 1);
        }
        if(i >= 3 && fabs(r[i][i] - r[i - 1][i - 1]) <= 1e-6 * (1 + fabs(r[i][i]))) {
            *out = r[i][i] * (side == 0 ? b - a : 1);
            return true;
        }
    }
    return false;
}
