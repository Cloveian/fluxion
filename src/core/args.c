#include "args.h"
#include "core/settings.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "engine/parser.h"
#include "engine/cas/cas.h"
#include "editor/editor.h"

int args_split(char *src, char **piece, int max) {
    char *s;
    int depth = 0, pieces = 1;

    piece[0] = src;
    for(s = src; *s != '\0'; s++) {
        if(*s == '(')
            depth++;
        else if(*s == ')')
            depth--;
        else if(depth == 0 && *s == ',') {
            if(pieces == max)
                return 0;
            *s = '\0';
            piece[pieces++] = s + 1;
        }
    }
    return pieces;
}

pcas_ast_t *args_parse(const char *s, pcas_error_t *err) {
    pcas_ast_t *e;

    *err = E_SUCCESS;
    e = parse((const uint8_t *)s, strlen(s), str_table, err);
    if(*err != E_SUCCESS || e == NULL) {
        ast_Cleanup(e);
        if(*err == E_SUCCESS)
            *err = E_GENERIC;
        return NULL;
    }
    return e;
}

pcas_ast_t *args_parse_deg(const char *s, pcas_error_t *err) {
    pcas_ast_t *e = args_parse(s, err);

    if(e != NULL && setting_angle == ANGLE_DEGREES)
        e = degrees_in(e);
    return e;
}

int args_read(char *src, pcas_ast_t **args, int max, pcas_error_t *err) {
    char *piece[ARGS_LIMIT];
    int n, i;

    n = args_split(src, piece, max);
    for(i = 0; i < n; i++) {
        if((args[i] = args_parse(piece[i], err)) == NULL) {
            while(i > 0)
                ast_Cleanup(args[--i]);
            return -1;
        }
    }
    return n;
}

/* the top level sign at s, '<' '>' or '=' with len chars (<= typed as two counts as one). 0 if none */
static char rel_at(const char *s, int *len) {
    char c = *s;

    *len = 1;
    if(c == CH_LE || c == CH_GE)
        return c == CH_LE ? '<' : '>';
    if((c == '<' || c == '>') && s[1] == '=')
        *len = 2;
    return c == '<' || c == '>' || c == '=' ? c : 0;
}

/* s without the spaces on its ends, cut in place */
static char *trim(char *s) {
    char *e;

    while(*s == ' ')
        s++;
    for(e = s + strlen(s); e > s && e[-1] == ' '; e--)
        e[-1] = '\0';
    return s;
}

/* piece[i] gets lo, hi after it (the 2 pieces a range was), pieces after it move up. false when there's no room */
static bool split_in(char **piece, int *n, int room, int i, char *lo, char *hi) {
    int j;

    if(*n == room)
        return false;
    for(j = *n; j > i + 1; j--)
        piece[j] = piece[j - 1];
    (*n)++;
    piece[i] = lo;
    piece[i + 1] = hi;
    return true;
}

int args_forms(char **piece, int n, int room, int var_at, bool points, const char **why) {
    char *var = NULL, *at[3], *lo, *hi, *mid, kind[3], *tmp;
    int len[3], i, j, k, depth;
    Symbol sym;
    char c;

    *why = NULL;
    for(i = 1; i < n; i++) {
        k = 0;
        depth = 0;
        for(tmp = piece[i]; *tmp != '\0' && k < 3; tmp++) {
            if(*tmp == '(')
                depth++;
            else if(*tmp == ')')
                depth--;
            else if(depth == 0 && (c = rel_at(tmp, &len[k])) != 0) {
                kind[k] = c;
                at[k++] = tmp;
                tmp += len[k - 1] - 1;
            }
        }
        if(k == 2 && kind[0] == kind[1] && kind[0] != '=') {
            /* a <= x <= b */
            lo = piece[i];
            mid = at[0] + len[0];
            hi = at[1] + len[1];
            *at[0] = *at[1] = '\0';
            mid = trim(mid);
            if(!args_var(mid, &sym, NULL)) {
                *why = "a<=x<=b: 1 letter";
                return -1;
            }
            if(var != NULL && strcmp(var, mid) != 0) {
                *why = "letters: differ";
                return -1;
            }
            if(!split_in(piece, &n, room, i, kind[0] == '<' ? lo : hi, kind[0] == '<' ? hi : lo)) {
                *why = "too many args";
                return -1;
            }
            var = mid;
            i++;
        } else if(points && k == 1 && kind[0] == '=') {
            /* x = a */
            lo = piece[i];
            hi = at[0] + len[0];
            *at[0] = '\0';
            lo = trim(lo);
            if(!args_var(lo, &sym, NULL)) {
                *why = "x=a: 1 letter";
                return -1;
            }
            if(var != NULL && strcmp(var, lo) != 0) {
                *why = "letters: differ";
                return -1;
            }
            piece[i] = hi;
            var = lo;
        }
    }
    if(var == NULL)
        return n;
    if(var_at < 0 ? strcmp(piece[n - 1], var) == 0 : var_at < n && strcmp(piece[var_at], var) == 0)
        return n; /* typed out as well */
    if(var_at < 0)
        var_at = n;
    if(n == room || var_at > n) {
        *why = "too many args";
        return -1;
    }
    for(j = n; j > var_at; j--)
        piece[j] = piece[j - 1];
    piece[var_at] = var;
    return n + 1;
}

int args_tuples(char **piece, int n, int room) {
    char *sub[ARGS_LIMIT], *s;
    int i, j, m, depth, len;

    for(i = 0; i < n; i++) {
        s = piece[i];
        len = (int)strlen(s);
        if(s[0] != '(' || s[len - 1] != ')')
            continue;
        for(j = 0, depth = 0; j < len - 1; j++) {
            depth += s[j] == '(' ? 1 : s[j] == ')' ? -1 : 0;
            if(depth == 0)
                break;
        }
        if(depth == 0)
            continue; /* (a)(b), the first bracket ends before the last */
        s[len - 1] = '\0';
        m = args_split(s + 1, sub, ARGS_LIMIT);
        if(m == 0)
            return -1;
        if(m < 2) {
            s[len - 1] = ')';
            continue;
        }
        if(n - 1 + m > room)
            return -1;
        for(j = n - 1; j > i; j--)
            piece[j + m - 1] = piece[j];
        for(j = 0; j < m; j++)
            piece[i + j] = sub[j];
        n += m - 1;
        i += m - 1;
    }
    return n;
}

int args_read_forms(char *src, pcas_ast_t **args, int max, int var_at, int flags, const char **why, pcas_error_t *err) {
    char *piece[ARGS_LIMIT];
    int n, i;

    *why = NULL;
    n = args_split(src, piece, ARGS_LIMIT);
    if(n > 0 && (flags & FORM_TUPLES))
        n = args_tuples(piece, n, max);
    if(n < 0)
        return 0; /* too many, the wrong count */
    if(n > 0)
        n = args_forms(piece, n, max, var_at, (flags & FORM_POINTS) != 0, why);
    if(n > max)
        return 0; /* the wrong count, like args_read */
    if(n < 0)
        return -1;
    for(i = 0; i < n; i++) {
        if((args[i] = args_parse(piece[i], err)) == NULL) {
            while(i > 0)
                ast_Cleanup(args[--i]);
            return -1;
        }
    }
    return n;
}

enum { CALL_INTEGRAL, CALL_LIMIT, CALL_COUNT };
static const char *const calls[CALL_COUNT] = { "integral", "limit" };

typedef struct {
    char *s;
    size_t len, cap;
    bool bad;
} sbuf_t;

static void sput(sbuf_t *b, const char *t, size_t n) {
    if(b->bad)
        return;
    if(b->len + n + 1 > b->cap) {
        char *s = pcas_realloc(b->s, (b->len + n + 1) * 2);

        if(s == NULL) {
            b->bad = true;
            return;
        }
        b->s = s;
        b->cap = (b->len + n + 1) * 2;
    }
    memcpy(b->s + b->len, t, n);
    b->len += n;
    b->s[b->len] = '\0';
}

static void rewrite(sbuf_t *out, const char *s, size_t len);

/* one call's inside, [f, a <= x <= b] as [f, x, a, b] and [f, x = a] as [f, x, a]. what was typed when it isn't one of those */
static void call_out(sbuf_t *out, int c, const char *inner, size_t len) {
    sbuf_t in = { NULL, 0, 0, false };
    char *piece[ARGS_LIMIT], *orig;
    const char *why;
    int n, m, i;

    rewrite(&in, inner, len); /* calls inside it first */
    sput(&in, "", 1);
    orig = in.bad ? NULL : malloc(in.len);
    if(orig == NULL) {
        in.bad = true;
    } else {
        memcpy(orig, in.s, in.len);
        n = args_split(in.s, piece, ARGS_LIMIT);
        m = n >= 2 ? args_forms(piece, n, ARGS_LIMIT, 1, c != CALL_INTEGRAL, &why) : n;
        if(m == 3 && c == CALL_LIMIT && piece[2][0] != '\0') {
            /* x = 0+ and x = 0- are the one sided ones, the side goes on the end as 1 or -1 */
            size_t k = strlen(piece[2]) - 1;

            if(piece[2][k] == '+' || piece[2][k] == '_') {
                piece[3] = piece[2][k] == '+' ? (char *)"1" : (char *)"-1";
                piece[2][k] = '\0';
                m = 4;
            }
        }
        if(m <= 0) {
            sput(out, orig, strlen(orig));
        } else {
            for(i = 0; i < m; i++) {
                if(i > 0)
                    sput(out, ",", 1);
                sput(out, piece[i], strlen(piece[i]));
            }
        }
    }
    if(in.bad)
        out->bad = true;
    free(orig);
    free(in.s);
}

static void rewrite(sbuf_t *out, const char *s, size_t len) {
    size_t i = 0, j, k;
    int depth, c;

    while(i < len && !out->bad) {
        for(c = 0; c < CALL_COUNT; c++)
            if((i == 0 || !isalpha((unsigned char)s[i - 1])) && strncmp(s + i, calls[c], strlen(calls[c])) == 0 && s[i + strlen(calls[c])] == '(')
                break;
        if(c == CALL_COUNT) {
            sput(out, s + i++, 1);
            continue;
        }
        k = i + strlen(calls[c]) + 1;
        for(j = k, depth = 1; j < len && depth > 0; j++)
            depth += s[j] == '(' ? 1 : s[j] == ')' ? -1 : 0;
        if(depth != 0) {
            sput(out, s + i, len - i); /* never closed, leave it */
            return;
        }
        j--; /* the ) */
        sput(out, s + i, k - i);
        call_out(out, c, s + k, j - k);
        sput(out, ")", 1);
        i = j + 1;
    }
}

char *args_calls(const char *src) {
    sbuf_t out = { NULL, 0, 0, false };

    rewrite(&out, src, strlen(src));
    if(out.bad || out.s == NULL || strcmp(out.s, src) == 0) {
        free(out.s);
        return NULL;
    }
    return out.s;
}

bool args_var(const char *s, Symbol *var, char *shown) {
    if(strcmp(s, "theta") == 0) {
        *var = SYM_THETA;
        if(shown != NULL)
            *shown = CH_THETA;
        return true;
    }
    if(s[0] >= 'A' && s[0] <= 'Z' && s[1] == '\0') {
        *var = (Symbol)s[0];
        if(shown != NULL)
            *shown = (char)(s[0] - 'A' + 'a');
        return true;
    }
    if(sym_read_name(s, (unsigned)strlen(s), var) == strlen(s)) { /* a declared name, shown as 1 + its place */
        if(shown != NULL)
            *shown = (char)(1 + (*var - SYM_NAME0));
        return true;
    }
    return false;
}

/*
    the line inside solve(eq [,x]). the engine's parser has no =, so the line is split
    here: at the = and the last comma outside brackets. no variable: x. *rhs is NULL
    with no =, *rel the < > <= >= when it's one of those instead. takes src apart
    (mutates src! careful). NULL when it read, or what to say
*/
const char *read_equation(char *src, pcas_ast_t **lhs, pcas_ast_t **rhs, Symbol *var, char *shown, char *rel) {
    char *eq = NULL, *comma = NULL, *s;
    pcas_error_t err;
    int depth = 0;

    *lhs = *rhs = NULL;
    *var = SYM_X;
    *shown = 'x';
    *rel = 0;
    for(s = src; *s != '\0'; s++) {
        if(*s == '(')
            depth++;
        else if(*s == ')')
            depth--;
        else if(depth == 0 && eq == NULL && (*s == '<' || *s == '>' || *s == CH_LE || *s == CH_GE)) {
            /* an inequality, ineq.c does those. < then = typed as two counts as <= */
            *rel = *s;
            if((*s == '<' || *s == '>') && s[1] == '=') {
                *rel = *s == '<' ? CH_LE : CH_GE;
                *s++ = ' '; /* the left side gets a space at the end, the = is where it splits */
            }
            eq = s;
        } else if(depth == 0 && *s == '=' && eq == NULL)
            eq = s;
        else if(depth == 0 && *s == ',')
            comma = s;
    }

    if(comma != NULL) {
        *comma = '\0';
        if(!args_var(comma + 1, var, shown))
            return "solve(eq [,x])";
    }

    if(eq != NULL)
        *eq = '\0';
    *lhs = parse((const uint8_t *)src, strlen(src), str_table, &err);
    if(err == E_SUCCESS && eq != NULL)
        *rhs = parse((const uint8_t *)eq + 1, strlen(eq + 1), str_table, &err);

    if(err != E_SUCCESS || *lhs == NULL || (eq != NULL && *rhs == NULL)) {
        ast_Cleanup(*lhs);
        ast_Cleanup(*rhs);
        *lhs = *rhs = NULL;
        return err != E_SUCCESS ? error_text[err] : "solve(eq [,x])";
    }
    return NULL;
}

/*
    system(eq, eq, ..., x, y). the pieces between the top level commas with an =
    are equations, the rest are the variables. no variables given, it takes the
    letters it finds, a to z. writes into src like the other two. NULL when eqs
    (each lhs - rhs), vars and shown are filled and count is how many, else what to say
*/
const char *read_system(char *src, pcas_ast_t **eqs, Symbol *vars, char *shown, int *count) {
    pcas_ast_t *rhs;
    char *piece[2 * SYSTEM_MAX], *s;
    pcas_error_t err = E_SUCCESS;
    int depth = 0, pieces = 1, n = 0, nvars = 0, i;
    bool too_many = false;

    piece[0] = src;
    for(s = src; *s != '\0'; s++) {
        if(*s == '(')
            depth++;
        else if(*s == ')')
            depth--;
        else if(depth == 0 && *s == ',') {
            if(pieces == 2 * SYSTEM_MAX) {
                too_many = true;
                break;
            }
            *s = '\0';
            piece[pieces++] = s + 1;
        }
    }

    for(i = 0; i < pieces; i++) {
        char *eq = strchr(piece[i], '=');

        if(eq == NULL) {
            if(nvars == SYSTEM_MAX || !args_var(piece[i], &vars[nvars], &shown[nvars]))
                break;
            nvars++;
            continue;
        }
        if(n == SYSTEM_MAX) {
            too_many = true;
            break;
        }
        *eq = '\0';
        eqs[n] = parse((const uint8_t *)piece[i], strlen(piece[i]), str_table, &err);
        rhs = err == E_SUCCESS ? parse((const uint8_t *)eq + 1, strlen(eq + 1), str_table, &err) : NULL;
        if(err != E_SUCCESS || eqs[n] == NULL || rhs == NULL) {
            ast_Cleanup(rhs);
            break;
        }
        eqs[n] = ast_MakeBinary(OP_ADD, eqs[n], ast_MakeBinary(OP_MULT, ast_MakeInt(-1), rhs));
        n++;
    }

    /* nothing named, so whatever letters turn up. alphabetical, not the order they're typed in */
    if(i == pieces && nvars == 0) {
        bool seen[26] = { false };
        char c;

        /* the pieces are still one buffer, just with zeros where the commas were */
        for(s = src; s < piece[pieces - 1] + strlen(piece[pieces - 1]); s++)
            if(*s >= 'A' && *s <= 'Z')
                seen[*s - 'A'] = true;
        for(c = 'A'; c <= 'Z' && nvars < SYSTEM_MAX; c++)
            if(seen[c - 'A']) {
                vars[nvars] = (Symbol)c;
                shown[nvars++] = (char)(c - 'A' + 'a');
            }
    }

    if(i < pieces || n == 0 || n != nvars) {
        for(i = 0; i < n; i++)
            ast_Cleanup(eqs[i]);
        return err != E_SUCCESS ? error_text[err]
               : too_many ? "max 6 equations"
               : "system(eq1, eq2 [,x, y])";
    }
    *count = n;
    return NULL;
}

/*
    the f and the variable of asym(f [,x]) and domain(f [,x]): split at the last comma
    outside brackets (writes into src), parsed, in radians. NULL with *why
    set to what went wrong, usage is the line for a bad variable
*/
pcas_ast_t *read_f(char *src, const char *usage, Symbol *var, char *shown, const char **why) {
    pcas_ast_t *e;
    pcas_error_t err;
    char *comma = NULL, *s;
    int depth = 0;

    *var = SYM_X;
    *shown = 'x';
    for(s = src; *s != '\0'; s++) {
        if(*s == '(')
            depth++;
        else if(*s == ')')
            depth--;
        else if(depth == 0 && *s == ',')
            comma = s;
    }
    if(comma != NULL) {
        *comma = '\0';
        if(!args_var(comma + 1, var, shown)) {
            *why = usage;
            return NULL;
        }
    }

    e = parse((const uint8_t *)src, strlen(src), str_table, &err);
    if(err != E_SUCCESS || e == NULL) {
        if(e != NULL)
            ast_Cleanup(e);
        *why = error_text[err];
        return NULL;
    }
    if(setting_angle == ANGLE_DEGREES)
        e = degrees_in(e);
    return e;
}
