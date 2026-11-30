#include "args.h"
#include "settings.h"

#include <string.h>

#include "engine/parser.h"
#include "engine/cas/cas.h"
#include "editor/editor.h"
#include "render/layout.h"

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

int args_forms(char **piece, int n, int room, bool points) {
    char *var = NULL, *at[3], *lo, *hi, *mid, kind[3], *tmp;
    int len[3], i, j, k, depth;
    Symbol sym;
    char c;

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
            if(!args_var(mid, &sym, NULL) || n == room || (var != NULL && strcmp(var, mid) != 0))
                return -1;
            for(j = n; j > i + 1; j--)
                piece[j] = piece[j - 1];
            n++;
            piece[i] = kind[0] == '<' ? lo : hi;
            piece[i + 1] = kind[0] == '<' ? hi : lo;
            var = mid;
            i++;
        } else if(points && k == 1 && kind[0] == '=') {
            /* x = a */
            lo = piece[i];
            hi = at[0] + len[0];
            *at[0] = '\0';
            lo = trim(lo);
            if(!args_var(lo, &sym, NULL) || (var != NULL && strcmp(var, lo) != 0))
                return -1;
            piece[i] = hi;
            var = lo;
        }
    }
    if(var != NULL && strcmp(piece[n - 1], var) != 0) {
        if(n == room)
            return -1;
        piece[n++] = var;
    }
    return n;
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
    return false;
}
