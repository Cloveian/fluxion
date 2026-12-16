#include "core/commands/shapes.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/numval.h"
#include "core/settings.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"
#include "editor/editor.h"

/*
    the area / volume / whatever formulas for one shape, all of them in one go.
    the formulas are kept as engine text with $0 $1 $2 where the pieces go,
    pasted in and parsed fresh every time. a lot easier to read and fix than
    building pi r^2 out of ast_MakeBinary calls, and the parser's fast enough
    for ten lines. letters are fine, circle(r) gives the formula itself
*/

#define ARGS_MAX 3
#define LINES_MAX 4
#define EPS 1e-5F

/* @ is half a turn, 180 or pi by the angle mode. a line with one in it is an
   angle and gets the degree sign. and _ is minus, - is the negative sign in
   str_table */
static const struct {
    const char *name, *usage;
    int args;
    struct {
        const char *label, *formula;
    } lines[LINES_MAX];
} shapes[] = {
#ifndef FLX_NO_CIRCLE
    { "circle", "circle(r)", 1,
      { { "area", "pi*$0^2" }, { "circumference", "2*pi*$0" }, { "diameter", "2*$0" } } },
#endif
#ifndef FLX_NO_RECT
    { "rect", "rect(l, w)", 2,
      { { "area", "$0*$1" }, { "perimeter", "2*$0+2*$1" }, { "diagonal", "sqrt($0^2+$1^2)" } } },
#endif
#ifndef FLX_NO_SQUARE
    { "square", "square(s)", 1,
      { { "area", "$0^2" }, { "perimeter", "4*$0" }, { "diagonal", "$0*sqrt(2)" } } },
#endif
#ifndef FLX_NO_TRAP
    { "trap", "trap(a, b, h), a b parallel", 3,
      { { "area", "($0+$1)*$2/2" } } },
#endif
#ifndef FLX_NO_SPHERE
    { "sphere", "sphere(r)", 1,
      { { "volume", "4/3*pi*$0^3" }, { "surface area", "4*pi*$0^2" } } },
#endif
#ifndef FLX_NO_CYL
    { "cyl", "cyl(r, h)", 2,
      { { "volume", "pi*$0^2*$1" }, { "surface area", "2*pi*$0^2+2*pi*$0*$1" }, { "side area", "2*pi*$0*$1" } } },
#endif
#ifndef FLX_NO_CONE
    /* the slant goes into the surface area whole, sqrt and all */
    { "cone", "cone(r, h)", 2,
      { { "volume", "pi*$0^2*$1/3" }, { "slant", "sqrt($0^2+$1^2)" },
        { "surface area", "pi*$0^2+pi*$0*sqrt($0^2+$1^2)" } } },
#endif
#ifndef FLX_NO_CUBE
    { "cube", "cube(s)", 1,
      { { "volume", "$0^3" }, { "surface area", "6*$0^2" }, { "diagonal", "$0*sqrt(3)" } } },
#endif
#ifndef FLX_NO_BOX
    { "box", "box(l, w, h)", 3,
      { { "volume", "$0*$1*$2" }, { "surface area", "2*($0*$1+$0*$2+$1*$2)" }, { "diagonal", "sqrt($0^2+$1^2+$2^2)" } } },
#endif
#ifndef FLX_NO_POLYGON
    /* regular polygon for the each-angle ones, the sum and diagonals don't care */
    { "polygon", "polygon(n)", 1,
      { { "angle sum", "($0_2)*@" }, { "interior", "($0_2)*@/$0" }, { "exterior", "2*@/$0" },
        { "diagonals", "$0*($0_3)/2" } } },
#endif
    { NULL }
};

/* each piece on its own first, so a typo gets the parser's message and not some
   mess from inside a formula. only plain numbers get judged, letters go through */
static const char *check(const char *s, bool sides) {
    pcas_error_t err;
    pcas_ast_t *e = args_parse_deg(s, &err);
    const char *msg = NULL;
    float x;

    if(e == NULL)
        return error_text[err];
    simplify(e, SIMP_ALL);
    approx(e);
    if(!pcas_cancelled && num_float(e, &x)) {
        if(sides && (x < 3 - EPS || fabsf(x - floorf(x + 0.5F)) > EPS))
            msg = "n: whole 3 or more";
        else if(!sides && x < 0)
            msg = "length: not negative";
    }
    ast_Cleanup(e);
    return msg;
}

/* the formula with the pieces in, each in brackets so 2*$0 with a+b in it
   stays 2(a+b). malloc'd, NULL when that fails */
static char *fill(const char *f, char **piece) {
    const char *half = setting_angle == ANGLE_DEGREES ? "180" : "pi", *s;
    size_t len = 1;
    char *out, *o;

    for(s = f; *s != '\0'; s++) {
        if(*s == '$')
            len += strlen(piece[*++s - '0']) + 2;
        else if(*s == '@')
            len += strlen(half);
        else
            len++;
    }
    if((out = malloc(len)) == NULL)
        return NULL;

    for(s = f, o = out; *s != '\0'; s++) {
        if(*s == '$') {
            const char *p = piece[*++s - '0'];

            *o++ = '(';
            strcpy(o, p);
            o += strlen(p);
            *o++ = ')';
        } else if(*s == '@') {
            strcpy(o, half);
            o += strlen(half);
        } else
            *o++ = *s;
    }
    *o = '\0';
    return out;
}

/* "area = 9pi", one line of the answer, added to col */
static const char *add_line(ans_t *col, const char *label, const char *formula, char **piece) {
    static const char deg[] = { CH_DEG, '\0' };
    char *text = fill(formula, piece);
    pcas_error_t err;
    pcas_ast_t *e;
    ans_t *row;

    if(text == NULL)
        return "no memory";
    e = args_parse_deg(text, &err);
    free(text);
    if(e == NULL)
        return error_text[err];
    simplify(e, SIMP_ALL);
    if(pcas_cancelled) {
        ast_Cleanup(e);
        return NULL;
    }

    row = ans_row(0);
    ans_add(row, ans_text(label, 0));
    ans_add(row, ans_space(1));
    ans_add(row, ans_text("=", 0));
    ans_add(row, ans_space(1));
    ans_add(row, value_ans(e));
    if(strchr(formula, '@') != NULL && setting_angle == ANGLE_DEGREES)
        ans_add(row, ans_text(deg, 0));
    ans_add(col, row);
    ast_Cleanup(e);
    return NULL;
}

bool shapes_run(const char *cmd, char *src) {
    char *piece[ARGS_MAX];
    const char *message = NULL;
    ans_t *out = NULL;
    clock_t start;
    int c, n, i;

    if(cmd == NULL)
        return false;
    for(c = 0; shapes[c].name != NULL; c++)
        if(strcmp(cmd, shapes[c].name) == 0)
            break;
    if(shapes[c].name == NULL)
        return false;

    n = args_split(src, piece, ARGS_MAX);
    if(n != shapes[c].args) {
        push_ans(NULL, shapes[c].usage, 0);
        return true;
    }

    start = clock();
    for(i = 0; i < n && message == NULL && !pcas_cancelled; i++)
        message = check(piece[i], strcmp(shapes[c].name, "polygon") == 0);

    if(message == NULL && !pcas_cancelled) {
        out = ans_col(0);
        for(i = 0; i < LINES_MAX && shapes[c].lines[i].label != NULL; i++) {
            message = add_line(out, shapes[c].lines[i].label, shapes[c].lines[i].formula, piece);
            if(message != NULL || pcas_cancelled)
                break;
        }
    }

    if(pcas_cancelled)
        message = pcas_oom ? "no memory" : "break";
    if(message != NULL) {
        ans_free(out);
        out = NULL;
    }
    push_ans(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    return true;
}
