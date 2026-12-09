#ifndef FLX_NO_TRIANGLE

#include "core/commands/tri/tri_cmds.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/numval.h"
#include "core/settings.h"

#include <math.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"
#include "editor/editor.h"

/* a piece as a plain number. pi/3 and sqrt(2) are fine, x isn't */
static bool number_of(const char *s, float *x, pcas_error_t *err) {
    pcas_ast_t *e = args_parse_deg(s, err);
    bool ok;

    if(e == NULL)
        return false;
    simplify(e, SIMP_ALL);
    approx(e);
    ok = num_float(e, x) && isfinite(*x);
    ast_Cleanup(e);
    return ok;
}

/* the angles that are still 0, from the three sides (cosine rule) */
static void angles_from_sides(const float *s, float *t) {
    int i;

    for(i = 0; i < 3; i++) {
        float a = s[(i + 1) % 3], b = s[(i + 2) % 3], c;

        if(t[i] != 0)
            continue;
        c = (a * a + b * b - s[i] * s[i]) / (2 * a * b);
        /* 3,4,5 lands a hair past 0 or 1 sometimes */
        c = c > 1 ? 1 : c < -1 ? -1 : c;
        t[i] = acosf(c);
    }
}

/* every side from one, once all three angles are there (sine rule) */
static void sides_from_angles(float *s, const float *t) {
    int i, k;

    for(k = 0; s[k] == 0; k++)
        ;
    for(i = 0; i < 3; i++)
        if(s[i] == 0)
            s[i] = s[k] * sinf(t[i]) / sinf(t[k]);
}

/*
    s are the sides, t[i] the angle across from s[i], radians, 0 = unknown.
    exactly 3 known with a side among them, the caller checked. fills in the
    rest and says how many triangles fit (the ambiguous ssa one can be 2, the
    other one goes in s2 t2), 0 with msg when none do
*/
static int solve_tri(float *s, float *t, float *s2, float *t2, const char **msg) {
    int ns = 0, na = 0, i, j, k, n = 0;
    float h, tk[2];

    for(i = 0; i < 3; i++) {
        ns += s[i] != 0;
        na += t[i] != 0;
    }

    /* aas / asa: the third angle is what's left of 180, then the sine rule */
    if(na == 2) {
        for(i = 0; t[i] != 0; i++)
            ;
        t[i] = PI - t[(i + 1) % 3] - t[(i + 2) % 3];
        sides_from_angles(s, t);
        return 1;
    }

    if(ns == 3) {
        for(i = 0; i < 3; i++)
            if(s[i] >= s[(i + 1) % 3] + s[(i + 2) % 3]) {
                *msg = "sides: no triangle";
                return 0;
            }
        angles_from_sides(s, t);
        return 1;
    }

    /* two sides and an angle. i is the missing side */
    for(i = 0; s[i] != 0; i++)
        ;
    j = (i + 1) % 3;
    k = (i + 2) % 3;

    /* sas, the angle's between them, so the cosine rule straight away */
    if(t[i] != 0) {
        s[i] = sqrtf(s[j] * s[j] + s[k] * s[k] - 2 * s[j] * s[k] * cosf(t[i]));
        angles_from_sides(s, t);
        return 1;
    }

    /* ssa. j is the side with its angle known, so swap if it's the other way */
    if(t[j] == 0) {
        int swap = j;

        j = k;
        k = swap;
    }
    h = s[k] * sinf(t[j]) / s[j];
    if(h > 1 + EPS) {
        *msg = "side: too short";
        return 0;
    }
    if(h > 1)
        h = 1;
    tk[0] = asinf(h);
    tk[1] = PI - tk[0];

    /* acute one first. the obtuse one only if it still fits and isn't the
       same triangle again (h = 1, a right angle) */
    for(n = 0, i = 0; i < 2; i++) {
        float *ss = n == 0 ? s : s2, *tt = n == 0 ? t : t2;
        int m = 3 - j - k;

        if(i == 1 && h > 1 - EPS)
            break;
        if(t[j] + tk[i] >= PI - EPS)
            continue;
        if(n == 1) {
            memcpy(s2, s, 3 * sizeof(float));
            memcpy(t2, t, 3 * sizeof(float));
            s2[m] = 0;
            t2[m] = 0;
        }
        tt[k] = tk[i];
        tt[m] = PI - tt[j] - tt[k];
        sides_from_angles(ss, tt);
        n++;
    }
    if(n == 0)
        *msg = "angle: too big";
    return n;
}

/* "ab = 36.8699" with the degree sign in degrees, one line of the answer */
static ans_t *value_line(const char *name, float x, bool angle) {
    char num[28];
    ans_t *row = ans_row(0);

    if(angle && setting_angle == ANGLE_DEGREES)
        x = x * 180 / PI;
    num_text(x, 6, num);
    if(angle && setting_angle == ANGLE_DEGREES) {
        size_t len = strlen(num);

        num[len] = CH_DEG;
        num[len + 1] = '\0';
    }

    ans_add(row, ans_text(name, 0));
    ans_add(row, ans_space(1));
    ans_add(row, ans_text("=", 0));
    ans_add(row, ans_space(1));
    ans_add(row, ans_text(num, 0));
    return row;
}

/* all six in the order they're typed, then the area */
static ans_t *tri_ans(const float *s, const float *t) {
    ans_t *col = ans_col(0);

    ans_add(col, value_line("a", s[0], false));
    ans_add(col, value_line("b", s[1], false));
    ans_add(col, value_line("c", s[2], false));
    ans_add(col, value_line("ab", t[2], true));
    ans_add(col, value_line("bc", t[0], true));
    ans_add(col, value_line("ca", t[1], true));
    ans_add(col, value_line("area", s[0] * s[1] * sinf(t[2]) / 2, false));
    return col;
}

static const char *run_triangle(char **piece, ans_t **out) {
    float s[3], t[3], s2[3], t2[3], v[ARGS_MAX], sum = 0;
    float limit = setting_angle == ANGLE_DEGREES ? 180 : PI;
    const char *msg = NULL;
    pcas_error_t err;
    int i, ns = 0, na = 0, n;

    for(i = 0; i < ARGS_MAX; i++) {
        v[i] = 0;
        if(piece[i][0] == '\0')
            continue;
        if(!number_of(piece[i], &v[i], &err))
            return err != E_SUCCESS ? error_text[err] : "args: numbers";
        if(v[i] < 0)
            return "sides angles: not negative";
        if(i < 3)
            ns += v[i] != 0;
        else {
            na += v[i] != 0;
            sum += v[i];
        }
    }

    if(ns + na < 3)
        return "args: 3 of 6 with a side";
    if(ns + na > 3)
        return "args: 3 of 6";
    if(ns == 0)
        return "args: no side";
    if(sum >= limit * (1 - EPS))
        return setting_angle == ANGLE_DEGREES ? "angles: under 180"
                                              : "angles: under pi";

    /* ab is across from c, bc from a, ca from b */
    for(i = 0; i < 3; i++)
        s[i] = v[i];
    t[2] = v[3] * PI / limit;
    t[0] = v[4] * PI / limit;
    t[1] = v[5] * PI / limit;

    n = solve_tri(s, t, s2, t2, &msg);
    if(n == 0)
        return msg;
    if(n == 1) {
        *out = tri_ans(s, t);
        return NULL;
    }

    /* both side by side with an or in the middle, so it's 7 lines and not 15.
       the outside is a column so push doesn't try to make an editor row of it */
    {
        ans_t *row = ans_row(0), *mid = ans_col(0);

        for(i = 0; i < 7; i++)
            ans_add(mid, i == 3 ? ans_text("or", 0) : ans_row(0));
        ans_add(row, tri_ans(s, t));
        ans_add(row, ans_space(6));
        ans_add(row, mid);
        ans_add(row, ans_space(6));
        ans_add(row, tri_ans(s2, t2));
        *out = ans_col(0);
        ans_add(*out, row);
    }
    return NULL;
}

static void triangle_run(tri_job_t *j) {
    j->message = run_triangle(j->piece, &j->out);
}

const tri_cmd_t tri_triangle_cmd = { "triangle", "triangle(a,b,c,ab,bc,ca), blank = ?", 6, 6, triangle_run };

#endif
