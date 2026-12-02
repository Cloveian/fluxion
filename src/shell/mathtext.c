#include "mathtext.h"

#include <ctype.h>
#include <string.h>

#include "editor/editor.h"

#define TEXT_MAX 120 /* plain text kept before it goes in a box */

static box_t *math(const char *s, int len, unsigned char level);

static bool run_char(char c) {
    return isalnum((unsigned char)c) || c == '.' || c == '\'';
}

/* index after the bracket that closes the one at s[i], len if it never does */
static int group_end(const char *s, int i, int len) {
    int depth = 0;

    for(; i < len; i++) {
        if(s[i] == '(')
            depth++;
        else if(s[i] == ')' && --depth == 0)
            return i + 1;
    }
    return len;
}

/* the operand at s[i] (a word, a bracket, f(x), any of them with ^ and an exponent), its end. i when there isn't one */
static int operand_end(const char *s, int i, int len) {
    int e = i, p;

    if(s[i] == '(') {
        e = group_end(s, i, len);
    } else if(run_char(s[i]) && s[i] != '\'') {
        while(e < len && run_char(s[e]))
            e++;
        if(e < len && s[e] == '(')
            e = group_end(s, e, len);
    } else {
        return i;
    }
    if(e < len && s[e] == '^') {
        p = e + 1;
        if(p < len && s[p] == '(') {
            e = group_end(s, p, len);
        } else {
            while(p < len && isalnum((unsigned char)s[p]))
                p++;
            if(p > e + 1)
                e = p;
        }
    }
    return e;
}

/* s[a..b) as math, a bracket around all of it dropped (the bar of a fraction and a raised exponent already group) */
static box_t *part(const char *s, int a, int b, unsigned char level) {
    if(s[a] == '(' && group_end(s, a, b) == b) {
        a++;
        b--;
    }
    return math(s + a, b - a, level);
}

static box_t *group(const char *s, int a, int b, unsigned char level) {
    box_t *g = layout_box(BOX_PARENS, level);

    layout_add(g, math(s + a + 1, b - a - 2, level));
    return g;
}

/* one operand with a bracket, a call or an exponent in it */
static box_t *item(const char *s, int a, int e, unsigned char level) {
    box_t *base, *sup;
    int b = a;

    if(s[a] == '(') {
        b = group_end(s, a, e);
        base = group(s, a, b, level);
    } else {
        base = layout_box(BOX_ROW, level);
        while(b < e && run_char(s[b]))
            b++;
        if(b - a == 4 && strncmp(s + a, "sqrt", 4) == 0 && b < e && s[b] == '(') {
            /* sqrt( gets a root sign */
            box_t *root = layout_box(BOX_ROOT, level);

            a = b;
            b = group_end(s, a, e);
            layout_add(root, math(s + a + 1, b - a - 2, level));
            layout_add(base, root);
        } else {
            layout_add(base, math(s + a, b - a, level));
            if(b < e && s[b] == '(') {
                a = b;
                b = group_end(s, a, e);
                layout_add(base, group(s, a, b, level));
            }
        }
    }
    if(b >= e || s[b] != '^')
        return base;
    sup = layout_box(BOX_SUP, level);
    layout_add(sup, base);
    layout_add(sup, part(s, b + 1, e, (unsigned char)(level + 1)));
    return sup;
}

/* 0/0 and inf/inf are forms to name, not fractions */
static bool is_fraction(const char *s, int a, int e, int f) {
    int i;

    if(s[a] == '0' && e - a == 1 && s[e + 1] == '0' && f - e == 2)
        return false;
    for(i = a; i + 3 <= f; i++)
        if(strncmp(s + i, "inf", 3) == 0)
            return false;
    return true;
}

/* int_a^b(body) with the sign taller than the body, the index after it. NULL when s[i..] isn't one */
static box_t *integral(const char *s, int i, int len, unsigned char level, int *end) {
    box_t *sign;
    int lo_end, hi_end, body_end;

    if(strncmp(s + i, "int_", 4) != 0)
        return NULL;
    for(lo_end = i + 4; lo_end < len && run_char(s[lo_end]); lo_end++)
        ;
    if(lo_end == i + 4 || lo_end >= len || s[lo_end] != '^')
        return NULL;
    for(hi_end = lo_end + 1; hi_end < len && run_char(s[hi_end]); hi_end++)
        ;
    if(hi_end == lo_end + 1 || hi_end >= len || s[hi_end] != '(')
        return NULL;
    body_end = group_end(s, hi_end, len);
    sign = layout_box(BOX_INTEGRAL, level);
    layout_add(sign, part(s, hi_end, body_end, level));
    layout_add(sign, part(s, lo_end + 1, hi_end, (unsigned char)(level + 1)));
    layout_add(sign, part(s, i + 4, lo_end, (unsigned char)(level + 1)));
    *end = body_end;
    return sign;
}

static void flush(box_t *row, char *buf, int *n, unsigned char level) {
    if(*n > 0) {
        buf[*n] = '\0';
        layout_add(row, layout_text(buf, level));
        *n = 0;
    }
}

static box_t *math(const char *s, int len, unsigned char level) {
    box_t *row = layout_box(BOX_ROW, level), *frac;
    char buf[TEXT_MAX + 2];
    int n = 0, i = 0, e, f;

    while(i < len) {
        box_t *sign = i + 4 < len && s[i] == 'i' ? integral(s, i, len, level, &f) : NULL;

        if(sign != NULL) {
            flush(row, buf, &n, level);
            layout_add(row, sign);
            i = f;
            continue;
        }
        e = operand_end(s, i, len);
        if(e > i) {
            f = e < len && s[e] == '/' ? operand_end(s, e + 1, len) : 0;
            if(f > e + 1 && is_fraction(s, i, e, f)) {
                flush(row, buf, &n, level);
                frac = layout_box(BOX_FRAC, level);
                layout_add(frac, part(s, i, e, level));
                layout_add(frac, part(s, e + 1, f, level));
                layout_add(row, frac);
                i = f;
            } else if(s[i] != '(' && !memchr(s + i, '(', (size_t)(e - i)) && !memchr(s + i, '^', (size_t)(e - i))) {
                /* a plain word, pi inf and int are signs */
                if(n + (e - i) > TEXT_MAX)
                    flush(row, buf, &n, level);
                if(e - i == 2 && strncmp(s + i, "pi", 2) == 0)
                    buf[n++] = CH_PI;
                else if(e - i == 3 && strncmp(s + i, "inf", 3) == 0)
                    buf[n++] = CH_INF;
                else if(e - i == 3 && strncmp(s + i, "int", 3) == 0)
                    buf[n++] = CH_INTEGRAL;
                else
                    for(f = i; f < e; f++)
                        buf[n++] = s[f];
                i = e;
            } else {
                flush(row, buf, &n, level);
                layout_add(row, item(s, i, e, level));
                i = e;
            }
            continue;
        }
        if(n > TEXT_MAX)
            flush(row, buf, &n, level);
        if(s[i] == '<' && i + 1 < len && s[i + 1] == '=') {
            buf[n++] = CH_LE;
            i++;
        } else if(s[i] == '>' && i + 1 < len && s[i + 1] == '=') {
            buf[n++] = CH_GE;
            i++;
        } else if(s[i] == '-' && i + 1 < len && s[i + 1] == '>') {
            buf[n++] = CH_ARROW;
            i++;
        } else if(s[i] == '!' && i + 1 < len && s[i + 1] == '=') {
            buf[n++] = CH_NE;
            i++;
        } else if(s[i] == '-') {
            buf[n++] = CH_MINUS;
        } else if(s[i] == '*') {
            buf[n++] = CH_CDOT;
        } else {
            buf[n++] = s[i];
        }
        i++;
    }
    flush(row, buf, &n, level);
    return row;
}

box_t *mathtext(const char *s) {
    return math(s, (int)strlen(s), 0);
}

void mathtext_glyphs(char *out, size_t size, const char *s) {
    size_t n = 0;
    char prev = ' ';

    for(; *s != '\0' && n + 1 < size; prev = *s++) {
        bool word = !isalnum((unsigned char)prev);

        if(s[0] == '<' && s[1] == '=') {
            out[n++] = CH_LE;
            s++;
        } else if(s[0] == '>' && s[1] == '=') {
            out[n++] = CH_GE;
            s++;
        } else if(s[0] == '!' && s[1] == '=') {
            out[n++] = CH_NE;
            s++;
        } else if(s[0] == '-' && s[1] == '>') {
            out[n++] = CH_ARROW;
            s++;
        } else if(word && strncmp(s, "pi", 2) == 0 && !isalnum((unsigned char)s[2])) {
            out[n++] = CH_PI;
            s++;
        } else if(word && strncmp(s, "inf", 3) == 0 && !isalnum((unsigned char)s[3])) {
            out[n++] = CH_INF;
            s += 2;
        } else {
            out[n++] = *s;
        }
    }
    out[n] = '\0';
}
