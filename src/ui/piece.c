#include "piece.h"

#include "app.h"
#include "core/args.h"
#include "calc1.h"
#include "core/numval.h"
#include "core/settings.h"

#include <math.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"
#include "editor/editor.h"
#include "render/draw.h"

/*
    piecewise(f1, c1, f2, c2, ... [,x=v]). the engine has no conditions and its
    parser has no < or >, so the line never goes to it whole. the arguments get
    split at the commas, then each condition again at its signs, and every bit
    that's left is plain enough to parse. no x=v and it just shows the pieces.
    with one the conditions get checked as floats in order, and the first that
    holds is worked out exactly
*/

#define PIECES_MAX 8
#define ARGS_MAX (2 * PIECES_MAX + 1)
/* 1 < x <= 3 is 3 sides, room for one more */
#define SIDES_MAX 4
#define EPS 1e-5F
/* a to z are bits 0-25 in the letter masks, theta goes after */
#define THETA_BIT 26

typedef struct {
    pcas_ast_t *side[SIDES_MAX];
    char rel[SIDES_MAX - 1]; /* the way it's drawn, < > CH_LE CH_GE CH_NE or = */
    int n;
    unsigned long letters;
} cond_t;

/* the messages are all plain strings and don't say which condition, push keeps
   the pointer so a buffer would get rewritten under the older history lines */
static const char *usage = "piecewise(f1, c1, f2, c2, ... [,x=v])";

/* simplified for showing, degrees back out after */
static void exact(pcas_ast_t *e) {
    simplify(e, SIMP_ALL);
    if(setting_angle == ANGLE_DEGREES)
        degrees_out(e);
}

static unsigned long letters(const pcas_ast_t *e) {
    const pcas_ast_t *k;
    unsigned long m = 0;

    if(e->type == NODE_SYMBOL) {
        if(e->op.symbol >= SYM_A && e->op.symbol <= SYM_Z)
            return 1UL << (e->op.symbol - SYM_A);
        return e->op.symbol == SYM_THETA ? 1UL << THETA_BIT : 0;
    }
    if(e->type != NODE_OPERATOR)
        return 0;
    for(k = e->op.operator.base; k != NULL; k = k->next)
        m |= letters(k);
    return m;
}

static bool is_rel(char c) {
    return c == '<' || c == '>' || c == CH_LE || c == CH_GE || c == CH_NE || c == '=';
}

/*
    s cut at its top level signs and the sides parsed into c. the [math] popup
    ones come out of the editor as their own chars, but < then = typed as two
    is read as <= too. = on its own is allowed, x = 0 is a fine condition.
    NULL when it worked, a message when not (c->n says how many got parsed)
*/
static const char *read_cond(char *s, cond_t *c) {
    char *side[SIDES_MAX];
    pcas_error_t err;
    int depth = 0, n = 1, k;

    c->n = 0;
    c->letters = 0;
    side[0] = s;
    for(; *s != '\0'; s++) {
        bool two;
        char r;

        if(*s == '(')
            depth++;
        else if(*s == ')')
            depth--;
        if(depth != 0 || !is_rel(*s))
            continue;
        two = (*s == '<' || *s == '>') && s[1] == '=';
        r = two ? (*s == '<' ? CH_LE : CH_GE) : *s;
        if(n == SIDES_MAX)
            return "chains go up to 3 signs";
        *s = '\0';
        if(two)
            *++s = '\0';
        c->rel[n - 1] = r;
        side[n++] = s + 1;
    }
    if(n == 1)
        return "a condition isn't an inequality";

    for(k = 0; k < n; k++) {
        if((c->side[k] = args_parse_deg(side[k], &err)) == NULL)
            return error_text[err];
        c->n = k + 1;
        c->letters |= letters(c->side[k]);
    }
    if(c->letters == 0)
        return "a condition has no letter in it";
    return NULL;
}

static void cond_free(cond_t *c) {
    int k;

    for(k = 0; k < c->n; k++)
        ast_Cleanup(c->side[k]);
    c->n = 0;
}

/* 1 when c holds with var = v, 0 when it doesn't, -1 when a side isn't a plain
   number there (another letter, or i). a bit of slack on the = part, so 1/3
   against 0.333333 still counts as the edge */
static int holds(const cond_t *c, pcas_ast_t *var, pcas_ast_t *v) {
    float x[SIDES_MAX];
    int k;

    for(k = 0; k < c->n; k++) {
        pcas_ast_t *e = ast_Copy(c->side[k]);
        bool ok;

        if(e == NULL) /* oom */
            return -1;
        substitute(e, var, v);
        simplify(e, SIMP_ALL);
        approx(e);
        ok = num_float(e, &x[k]) && isfinite(x[k]);
        ast_Cleanup(e);
        if(!ok)
            return -1;
    }

    for(k = 0; k + 1 < c->n; k++) {
        float a = x[k], b = x[k + 1], big = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
        bool eq = fabsf(a - b) <= EPS * (big > 1 ? big : 1), ok;

        switch(c->rel[k]) {
        case '<': ok = a < b && !eq; break;
        case '>': ok = a > b && !eq; break;
        case CH_LE: ok = a < b || eq; break;
        case CH_GE: ok = a > b || eq; break;
        case CH_NE: ok = !eq; break;
        default: ok = eq; break;
        }
        if(!ok)
            return 0;
    }
    return 1;
}

/* 1 < x <= 3 with each side simplified, the signs spaced like domain's x >= 2 */
static ans_t *cond_ans(cond_t *c) {
    char op[2] = { 0, '\0' };
    ans_t *row = ans_row(0);
    int k;

    for(k = 0; k < c->n; k++) {
        if(k > 0) {
            op[0] = c->rel[k - 1];
            ans_add(row, ans_space(1));
            ans_add(row, ans_text(op, 0));
            ans_add(row, ans_space(1));
        }
        exact(c->side[k]);
        ans_add(row, value_ans(c->side[k]));
    }
    return row;
}

/* "x^2,  if  x < 0", a row each, no brace (yet) */
static ans_t *pieces_ans(pcas_ast_t **f, cond_t *c, int pieces) {
    ans_t *col = ans_col(0);
    int i;

    for(i = 0; i < pieces; i++) {
        ans_t *row = ans_row(0);

        exact(f[i]);
        ans_add(row, value_ans(f[i]));
        ans_add(row, ans_text(",", 0));
        ans_add(row, ans_space(2));
        ans_add(row, labelled_ans("if", cond_ans(&c[i])));
        ans_add(col, row);
    }
    return col;
}

/* the first piece whose condition holds at var = v, -1 for none (or one that can't be told) */
static int piece_at(const cond_t *c, int pieces, pcas_ast_t *var, pcas_ast_t *v) {
    int i;

    for(i = 0; i < pieces; i++)
        if(holds(&c[i], var, v) == 1)
            return i;
    return -1;
}

/* where a piece ends: the limit from each side (pieces lp and rp, -1 for none there) and f(a) from piece mid, then what kind of break it is */
static box_t *edge_box(pcas_ast_t **f, int lp, int rp, int mid, Symbol sym, pcas_ast_t *v, const char **message) {
    pcas_ast_t *left = lp >= 0 ? limit_at(f[lp], sym, v, -1) : NULL, *right = rp >= 0 ? limit_at(f[rp], sym, v, 1) : NULL, *at = NULL;
    pcas_ast_t *var = ast_MakeSymbol((char)sym);
    const char *verdict;
    double l, r, a;
    box_t *col = NULL;

    if(mid >= 0 && (at = ast_Copy(f[mid])) != NULL) {
        substitute(at, var, v);
        exact(at);
    }
    if(pcas_cancelled) {
        /* nothing to say, piece_run reads pcas_cancelled */
    } else if((left != NULL && has_operator(left, OP_LIMIT)) || (right != NULL && has_operator(right, OP_LIMIT))) {
        *message = "can't work that limit out";
    } else {
        if(left != NULL && right != NULL && approx_double(left, &l) && approx_double(right, &r)) {
            bool have = at != NULL && approx_double(at, &a);

            if(numbers_same(l, r))
                verdict = have && numbers_same(a, l) ? "continuous" : "removable discontinuity";
            else /* which side f(a) belogns to, if either */
                verdict = have && numbers_same(a, l) ? "jump, continuous from the left" : have && numbers_same(a, r) ? "jump, continuous from the right" : "jump discontinuity";
        } else if(left != NULL && right != NULL)
            verdict = "infinite discontinuity";
        else
            verdict = "defined on one side only";
        col = limits_box(left, right, at, verdict);
    }
    ast_Cleanup(left);
    ast_Cleanup(right);
    ast_Cleanup(at);
    ast_Cleanup(var);
    return col;
}

bool piece_run(const char *cmd, char *src, box_t *in) {
    pcas_ast_t *f[PIECES_MAX], *v = NULL, *vn = NULL, *var = NULL, *e = NULL;
    cond_t c[PIECES_MAX];
    char *arg[ARGS_MAX], *at = NULL;
    pcas_error_t err = E_SUCCESS;
    const char *message = NULL;
    ans_t *out = NULL;
    box_t *edge = NULL; /* limits_box is still a box */
    clock_t start;
    unsigned long both = ~0UL, bit = 0;
    Symbol sym = SYM_X;
    int n, pieces, got, i;

    if(cmd == NULL || strcmp(cmd, "piecewise") != 0)
        return false;

    n = args_split(src, arg, ARGS_MAX);
    if(n == 0) {
        push(in, NULL, "8 pieces at most", 0);
        return true;
    }

    /* an odd one out at the end is where to look, x=v with a letter on the left */
    if(n % 2 == 1) {
        char *p = arg[n - 1];

        if(strncmp(p, "theta=", 6) == 0) {
            sym = SYM_THETA;
            bit = 1UL << THETA_BIT;
            at = p + 6;
        } else if(p[0] >= 'A' && p[0] <= 'Z' && p[1] == '=') {
            sym = (Symbol)p[0];
            bit = 1UL << (p[0] - 'A');
            at = p + 2;
        } else {
            push(in, NULL, "every piece needs a condition after it", 0);
            return true;
        }
    }
    pieces = n / 2;
    if(pieces == 0) {
        push(in, NULL, usage, 0);
        return true;
    }

    for(got = 0; got < pieces && message == NULL; got++) {
        f[got] = args_parse_deg(arg[2 * got], &err);
        if(f[got] == NULL) {
            message = error_text[err];
            c[got].n = 0;
        } else if((message = read_cond(arg[2 * got + 1], &c[got])) == NULL)
            both &= c[got].letters;
    }
    if(message == NULL && both == 0)
        message = "conditions: 2 letters";
    if(message == NULL && at != NULL) {
        if((both & bit) == 0)
            message = "conditions: not the x=v letter";
        else if((v = args_parse_deg(at, &err)) == NULL)
            message = error_text[err];
    }

    start = clock();
    if(message == NULL && at == NULL)
        out = pieces_ans(f, c, pieces);
    else if(message == NULL) {
        int r = 0;

        /* the conditions only get the float of v, the piece gets v itself */
        var = ast_MakeSymbol((char)sym);
        vn = ast_Copy(v);
        if(vn == NULL) {
            r = -1; /* oom */
        } else {
            simplify(vn, SIMP_ALL);
            approx(vn);
        }
        for(i = 0; i < pieces && vn != NULL; i++) {
            r = holds(&c[i], var, vn);
            if(r != 0 || pcas_cancelled)
                break;
        }
        if(r < 0 || pcas_cancelled) {
            message = "a condition isn't a number there";
        } else {
            pcas_ast_t *pl = beside(vn, -1), *pr = beside(vn, 1);
            int lp = piece_at(c, pieces, var, pl), rp = piece_at(c, pieces, var, pr);

            ast_Cleanup(pl);
            ast_Cleanup(pr);
            if(r == 0 && lp < 0 && rp < 0) {
                message = "undefined there";
            } else if(r != 0 && lp == i && rp == i) {
                if((e = ast_Copy(f[i])) != NULL) {
                    substitute(e, var, v);
                    exact(e);
                }
            } else { /* the piece changes here, so the limits from each side are the question */
                edge = edge_box(f, lp, rp, r != 0 ? i : -1, sym, v, &message);
            }
        }
    }

    if(pcas_cancelled) {
        message = pcas_oom ? "out of memory" : "cancelled";
        layout_free(edge);
        ans_free(out);
        edge = NULL;
        out = NULL;
    } else if(message == NULL && out == NULL && edge == NULL)
        out = value_ans(e);
    if(edge != NULL)
        push(in, edge, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    else
        push_ans(in, out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));

    ast_Cleanup(e);
    ast_Cleanup(v);
    ast_Cleanup(vn);
    ast_Cleanup(var);
    for(i = 0; i < got; i++) {
        ast_Cleanup(f[i]);
        cond_free(&c[i]);
    }
    return true;
}
