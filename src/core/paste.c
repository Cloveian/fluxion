#include "core/paste.h"
#include "core/core.h"
#include "core/host.h"
#include "core/pick.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "engine/parser.h"
#include "engine/cas/steps.h"

/* system clipboard text as a row, NULL when it isn't math. other programs write - as a minus after something, a negative before it */
ed_row_t *row_from_text(const char *text) {
    char *engine = malloc(strlen(text) + 1), prev = '\0';
    ed_row_t *row = NULL;
    pcas_error_t err;
    pcas_ast_t *e;
    size_t n = 0;
    int i;

    if(engine == NULL)
        return NULL;
    for(; *text != '\0'; text++) {
        if(*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r')
            continue;
        if(isalpha((unsigned char)*text)) {
            /* a function name (2+ letters, ( after), pi, inf, e and i stay lowercase, any other letter is a variable, capital in the engine. x(x+68) is x times the bracket */
            const char *end = text;
            bool lower;

            while(isalpha((unsigned char)*end))
                end++;
            lower = (*end == '(' && end - text > 1) || (end - text == 2 && strncmp(text, "pi", 2) == 0) || (end - text == 3 && strncmp(text, "inf", 3) == 0) || (end - text == 1 && (*text == 'e' || *text == 'i'));
            for(; text < end; text++)
                engine[n++] = lower ? *text : (char)toupper((unsigned char)*text);
            text--;
            prev = 'a';
            continue;
        }
        engine[n++] = *text == '-' && (isalnum((unsigned char)prev) || prev == ')' || prev == '.' || prev == '!' || prev == '%') ? '_' : *text;
        prev = *text;
    }
    engine[n] = '\0';
    e = n > 0 ? parse((const uint8_t *)engine, n, str_table, &err) : NULL;
    free(engine);
    if(e != NULL && err == E_SUCCESS) {
        pcas_ast_t *found[STEPS_FOUND_MAX];
        int found_n;

        /* integral( and limit( are typed out like a command, laid out as math they'd lose their bounds */
        if(steps_find(e, OP_INTEGRAL, found, 0) > 0 || steps_find(e, OP_LIMIT, found, 0) > 0)
            err = E_GENERIC;
        /* the d/dx template has no point, deriv(f,x,3) laid out would export as nonsense */
        found_n = steps_find(e, OP_DERIV, found, 0);
        for(i = 0; i < found_n; i++)
            if(ast_ChildLength(found[i]) >= 3 && ast_ChildGet(found[i], 2)->type == NODE_NUMBER)
                err = E_GENERIC;
    }
    if(e == NULL || err != E_SUCCESS) {
        ast_Cleanup(e);
        return NULL;
    }
    row = ed_from_tree(e);
    ast_Cleanup(e);
    return row;
}

/* "expand((x+1)^9)" from another program, args read as math, = < > between two of them. false and nothing typed if it isn't a command */
#define PASTE_ITEMS_MAX 32 /* piecewise( with 4 pieces is about 26 */
typedef struct {
    ed_row_t *row; /* NULL for a plain character */
    char ch;
} paste_item_t;

/* text [from, to) as math into items, false if it isn't */
static bool paste_part(paste_item_t *items, int *n, const char *from, const char *to) {
    char *copy;
    ed_row_t *row;

    if(from == to)
        return true; /* triangle(3,4,5,,,) leaves them out */
    /* f(1) is a condition, as parsed the 1 would drop out, so it goes in as typed */
    if(to - from > 3 && (from[0] == 'f' || from[0] == 'F') && from[1] == '(' && to[-1] == ')' && *n + (to - from) < PASTE_ITEMS_MAX) {
        for(; from < to; from++) {
            items[*n].row = NULL;
            items[(*n)++].ch = *from;
        }
        return true;
    }
    copy = malloc((size_t)(to - from) + 1);
    if(copy == NULL)
        return false;
    memcpy(copy, from, (size_t)(to - from));
    copy[to - from] = '\0';
    row = *n < PASTE_ITEMS_MAX ? row_from_text(copy) : NULL;
    free(copy);
    if(row == NULL)
        return false;
    items[(*n)++].row = row;
    return true;
}

/* the ( at p opens a point, (1, 2): a comma before its matching ) */
static bool paste_tuple_at(const char *p, const char *end) {
    int depth = 0;

    for(; p < end; p++) {
        if(*p == '(')
            depth++;
        else if(*p == ')' && --depth == 0)
            return false;
        else if(*p == ',' && depth == 1)
            return true;
    }
    return false;
}

bool paste_command(const char *text) {
    char name[16];
    paste_item_t items[PASTE_ITEMS_MAX];
    const char *p = text, *start, *end, *piece;
    size_t len;
    int n = 0, depth = 0, i;
    bool ok = false, typed, tuple = false, after_tuple = false;

    memset(items, 0, sizeof items);
    while(isspace((unsigned char)*p))
        p++;
    for(len = 0; isalpha((unsigned char)p[len]) && len < sizeof name - 1; len++)
        name[len] = (char)tolower((unsigned char)p[len]);
    name[len] = '\0';
    typed = ed_is_command(name) || strcmp(name, "integral") == 0 || strcmp(name, "limit") == 0; /* the two templates are typed out too */
    if(len == 0 || p[len] != '(' || !typed)
        return false;
    start = p + len + 1;
    end = start + strlen(start);
    while(end > start && isspace((unsigned char)end[-1]))
        end--;
    if(end == start || end[-1] != ')')
        return false;
    end--; /* the last ) */
    piece = start;
    for(p = start; p <= end; p++) { /* split at the commas outside brackets, and at = < > */
        if(p < end && *p == '(' && depth == 0 && p == piece && paste_tuple_at(p, end)) {
            if(n >= PASTE_ITEMS_MAX - 1)
                goto done;
            items[n++].ch = '(';
            tuple = true;
            piece = p + 1;
            continue;
        }
        if(p < end && *p == '(')
            depth++;
        else if(p < end && *p == ')')
            depth--;
        if(depth < 0 && tuple) {
            if(!paste_part(items, &n, piece, p) || n >= PASTE_ITEMS_MAX - 1)
                goto done;
            items[n++].ch = ')';
            tuple = false;
            after_tuple = true;
            depth = 0;
            piece = p + 1;
            continue;
        }
        if(depth < 0)
            goto done;
        if(p == end || (depth == 0 && (*p == ',' || *p == '=' || *p == '<' || *p == '>'))) {
            if(!(after_tuple && p == piece) && !paste_part(items, &n, piece, p))
                goto done;
            if(p < end && n >= PASTE_ITEMS_MAX - 1)
                goto done;
            after_tuple = false;
            if(p < end) {
                bool two = (*p == '<' || *p == '>') && p[1] == '='; /* <= and >= are one character */

                items[n].ch = two ? (*p == '<' ? CH_LE : CH_GE) : *p;
                n++;
                p += two;
            }
            piece = p + 1;
        }
    }
    if(depth != 0)
        goto done;
    /* integral(, limit(, sum( and product( with plain arguments go in as the template */
    if(n % 2 == 1) {
        const ed_row_t *args[4];
        int k;
        bool plain = n / 2 + 1 <= 4;

        for(k = 0; plain && k < n; k++)
            plain = k % 2 == 0 ? items[k].row != NULL : items[k].row == NULL && items[k].ch == ',';
        for(k = 0; plain && k < n; k += 2)
            args[k / 2] = items[k].row;
        if(plain) {
            will_edit(false);
            if(ed_insert_call(&core.ed, name, args, n / 2 + 1)) {
                ok = true;
                goto done;
            }
        }
    }
    will_edit(false);
    type_text(&core.ed, name);
    ed_insert_char(&core.ed, '(');
    for(i = 0; i < n; i++) {
        if(items[i].row != NULL)
            ed_paste(&core.ed, items[i].row);
        else
            ed_insert_char(&core.ed, items[i].ch);
    }
    ed_insert_char(&core.ed, ')');
    ok = true;
done:
    for(i = 0; i < PASTE_ITEMS_MAX; i++)
        ed_row_free(items[i].row);
    return ok;
}

/* the end of the bracket group opening at s[i], -1 if it never closes */
static int text_group(const char *s, int i) {
    int depth = 0;

    for(; s[i] != '\0'; i++) {
        if(s[i] == '(')
            depth++;
        else if(s[i] == ')' && --depth == 0)
            return i;
    }
    return -1;
}

/* sin^2(x) the way a book writes it is (sin(x))^2, sin^-1(x) is asin(x). a new string, or the same one when there was none (not freed) */
static char *text_fn_powers(char *s) {
    static const char *const names[] = { "sinh", "cosh", "tanh", "sin", "cos", "tan", "cot", "sec", "csc", "ln", "log" };
    size_t len = strlen(s);
    char *out = malloc(2 * len + 1);
    int i = 0, o = 0, k, n, e0, e1, a, open;
    bool any = false, inv;

    if(out == NULL)
        return s;
    while(s[i] != '\0') {
        for(k = 0; k < (int)(sizeof names / sizeof names[0]); k++) {
            n = (int)strlen(names[k]);
            if(strncmp(s + i, names[k], (size_t)n) != 0 || (i > 0 && isalpha((unsigned char)s[i - 1])) || s[i + n] != '^')
                continue;
            e0 = i + n + 1;
            if(s[e0] == '(') {
                e1 = text_group(s, e0);
                if(e1 < 0)
                    continue;
                e0++; /* inside the bracket */
            } else {
                for(e1 = e0 + (s[e0] == '-'); isalnum((unsigned char)s[e1]) || s[e1] == '.'; e1++)
                    ;
            }
            open = s[e0 - 1] == '(' ? e1 + 1 : e1;
            if(e1 == e0 || (s[e0] == '-' && e1 == e0 + 1) || s[open] != '(')
                continue;
            a = text_group(s, open);
            if(a < 0)
                continue;
            inv = e1 - e0 == 2 && s[e0] == '-' && s[e0 + 1] == '1';
            if(inv && k >= 9) /* no aln */
                continue;
            out[o++] = inv ? 'a' : '(';
            memcpy(out + o, names[k], (size_t)n);
            o += n;
            memcpy(out + o, s + open, (size_t)(a - open + 1));
            o += a - open + 1;
            if(!inv) {
                out[o++] = ')';
                out[o++] = '^';
                out[o++] = '(';
                memcpy(out + o, s + e0, (size_t)(e1 - e0));
                o += e1 - e0;
                out[o++] = ')';
            }
            i = a + 1;
            any = true;
            break;
        }
        if(k == (int)(sizeof names / sizeof names[0]))
            out[o++] = s[i++];
    }
    out[o] = '\0';
    if(!any) {
        free(out);
        return s;
    }
    free(s);
    return out;
}

/* text from another program, or another Fluxion: the signs a page or a word processor writes as plain ones. a new string, NULL when it isn't plain math at all */
char *paste_norm(const char *text) {
    static const struct { const char *from, *to; } map[] = {
        { "\xC3\x97", "*" }, { "\xC2\xB7", "*" }, { "\xC3\xB7", "/" }, { "\xE2\x88\x92", "-" }, { "\xE2\x80\x93", "-" },
        { "\xC2\xB2", "^2" }, { "\xC2\xB3", "^3" }, { "\xCF\x80", "pi" }, { "\xE2\x88\x9A", "sqrt" }, { "\xCE\xB8", "theta" },
        { "\xE2\x88\x9E", "inf" }, { "\xE2\x89\xA4", "<=" }, { "\xE2\x89\xA5", ">=" }, { "**", "^" }, { "\xE2\x81\xA1", "" }
    };
    size_t len = strlen(text), o = 0;
    char *out;
    unsigned k;
    bool math = false, words = false;

    if(len > 400 || (out = malloc(4 * len + 1)) == NULL)
        return NULL;
    while(isspace((unsigned char)*text))
        text++;
    while(*text != '\0' && *text != '\n' && *text != '\r') { /* first line only */
        for(k = 0; k < sizeof map / sizeof map[0]; k++) {
            size_t n = strlen(map[k].from);

            if(strncmp(text, map[k].from, n) == 0) {
                strcpy(out + o, map[k].to);
                o += strlen(map[k].to);
                text += n;
                break;
            }
        }
        if(k < sizeof map / sizeof map[0])
            continue;
        if((unsigned char)*text >= 0x80 || (*text != '\t' && (unsigned char)*text < ' '))
            goto bad; /* something that isn't math */
        out[o++] = *text++;
    }
    while(o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\t'))
        o--;
    out[o] = '\0';
    for(k = 0; k < o; k++) {
        if(out[k] == ' ' || out[k] == '\t')
            words = true;
        else if(!isalpha((unsigned char)out[k]))
            math = true;
    }
    if(o == 0 || (words && !math)) /* a sentence, not math */
        goto bad;
    for(k = 0; k < 8; k++) { /* sin^2(cos^2(x)): a pass takes the outer one */
        char *next = text_fn_powers(out);

        if(next == out)
            break;
        out = next;
    }
    return out;
bad:
    free(out);
    return NULL;
}

/* the text typed in as it is, a - after a sign is a negative, ^ opens an exponent (x^2 and x^(n+1)) that ends where its number or word does. false when it has something an editor row can't hold */
bool paste_plain(const char *s, size_t n) {
    size_t i = 0, j;
    int depth;

    while(i < n) {
        char c = s[i];

        if(c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            i++;
        } else if(c == '^') {
            i++;
            ed_insert(&core.ed, ED_POW, NULL);
            if(i < n && s[i] == '(') { /* the bracket group is the exponent */
                for(j = i, depth = 0; j < n; j++) {
                    if(s[j] == '(')
                        depth++;
                    else if(s[j] == ')' && --depth == 0)
                        break;
                }
                if(j >= n)
                    return false;
                if(!paste_plain(s + i + 1, j - i - 1))
                    return false;
                i = j + 1;
            } else { /* -3, x, 2.5 */
                j = i;
                if(j < n && s[j] == '-')
                    j++;
                while(j < n && (isalnum((unsigned char)s[j]) || s[j] == '.'))
                    j++;
                if(!paste_plain(s + i, j - i))
                    return false;
                i = j;
            }
            ed_right(&core.ed); /* out of the exponent */
        } else if(c == '-' || c == '_') {
            ed_insert_char(&core.ed, ed_typed_char(&core.ed, ED_SUB));
            i++;
        } else if(isalnum((unsigned char)c) || strchr(".,()=<>!%+*/", c) != NULL) {
            ed_insert_char(&core.ed, isupper((unsigned char)c) ? (char)tolower((unsigned char)c) : c); /* the engine writes a variable as a capital */
            i++;
        } else {
            return false;
        }
    }
    return true;
}

/* the engine's text as plain as it goes: x for X, a plain minus, x^2 for x^(2), (3/8) for ((3)/(8)). in place, only shorter */
static void plain_text(char *text) {
    char *r = text, *w = text, *end;

    for(; *r != '\0'; ) {
        if(*r == '_') {
            *w++ = '-';
            r++;
        } else if(strncmp(r, "apply(", 6) == 0 && r[6] >= 'A' && r[6] <= 'Z' && r[7] == ',') { /* apply(F,x) is f(x) */
            *w++ = (char)(r[6] - 'A' + 'a');
            *w++ = '(';
            r += 8;
        } else if(*r >= 'A' && *r <= 'Z') {
            *w++ = (char)(*r++ - 'A' + 'a');
        } else if(r[0] == '^' && r[1] == '(') { /* a number or a letter in the exponent needs no brackets */
            for(end = r + 2; isdigit((unsigned char)*end) || *end == '.'; end++)
                ;
            if(end == r + 2 && isalpha((unsigned char)*end)) /* a lone letter, not 2x */
                end++;
            if(end > r + 2 && *end == ')' && !isalnum((unsigned char)end[1]) && end[1] != '.') { /* x^(2)y would read back as x^2y */
                *w++ = '^';
                for(r += 2; r < end; r++)
                    *w++ = (*r >= 'A' && *r <= 'Z') ? (char)(*r - 'A' + 'a') : *r;
                r++; /* the ) */
            } else {
                *w++ = *r++;
            }
        } else if(r[0] == '(' && r[1] == '(') { /* ((3)/(8)) is (3/8) */
            const char *a = r + 2, *ae, *b;

            for(ae = a; isalnum((unsigned char)*ae) || *ae == '.'; ae++)
                ;
            if(ae > a && ae[0] == ')' && ae[1] == '/' && ae[2] == '(') {
                b = ae + 3;
                for(end = (char *)b; isalnum((unsigned char)*end) || *end == '.'; end++)
                    ;
                if(end > b && end[0] == ')' && end[1] == ')') {
                    *w++ = '(';
                    for(; a < ae; a++)
                        *w++ = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
                    *w++ = '/';
                    for(; b < end; b++)
                        *w++ = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
                    *w++ = ')';
                    r = end + 2;
                    continue;
                }
            }
            *w++ = *r++;
        } else {
            *w++ = *r++;
        }
    }
    *w = '\0';
}

/* copied row out to other programs, as plain text */
void clipboard_share(const ed_row_t *row) {
    char *text = ed_row_to_engine(row);

    free(core.shared);
    core.shared = text;
    if(text == NULL)
        return;
    plain_text(text);
    host_clipboard_put(text);
}
