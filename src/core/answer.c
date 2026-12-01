#include "answer.h"

#include <stdlib.h>
#include <string.h>

static bool oom;

bool ans_oom(bool clear) {
    bool was = oom;

    if(clear)
        oom = false;
    return was;
}

static ans_t *make(ans_kind_t kind) {
    ans_t *a = calloc(1, sizeof *a);

    if(a == NULL)
        oom = true;
    else
        a->kind = kind;
    return a;
}

static ans_t *container(ans_kind_t kind, unsigned char level) {
    ans_t *a = make(kind);

    if(a != NULL)
        a->level = level;
    return a;
}

ans_t *ans_row(unsigned char level) { return container(ANS_ROW, level); }
ans_t *ans_col(unsigned char level) { return container(ANS_COL, level); }
ans_t *ans_sub(void) { return container(ANS_SUB, 0); }
ans_t *ans_parens(void) { return container(ANS_PARENS, 0); }

ans_t *ans_sum(pcas_ast_t *body, Symbol var, pcas_ast_t *lo, pcas_ast_t *hi) {
    ans_t *a = make(ANS_SUM);

    if(a == NULL || body == NULL || lo == NULL || hi == NULL) {
        ast_Cleanup(body);
        ast_Cleanup(lo);
        ast_Cleanup(hi);
        free(a);
        oom = true;
        return NULL;
    }
    a->tree = body;
    a->lo = lo;
    a->hi = hi;
    a->var = var;
    return a;
}

ans_t *ans_text(const char *text, unsigned char level) {
    ans_t *a = make(ANS_TEXT);

    if(a == NULL)
        return NULL;
    a->level = level;
    a->text = malloc(strlen(text) + 1);
    if(a->text == NULL) {
        oom = true;
        free(a);
        return NULL;
    }
    strcpy(a->text, text);
    return a;
}

ans_t *ans_space(int units) {
    ans_t *a = make(ANS_SPACE);

    if(a != NULL)
        a->units = units;
    return a;
}

ans_t *ans_expr(pcas_ast_t *tree, bool decimal) {
    ans_t *a = make(ANS_EXPR);

    if(a == NULL || tree == NULL) {
        if(tree != NULL)
            ast_Cleanup(tree);
        free(a);
        oom = true;
        return NULL;
    }
    a->tree = tree;
    a->decimal = decimal;
    return a;
}

void ans_add(ans_t *parent, ans_t *child) {
    ans_t *k;

    if(parent == NULL) {
        ans_free(child); /* it was handed over, so it goes with the parent that failed */
        return;
    }
    if(child == NULL)
        return;
    if(parent->child == NULL) {
        parent->child = child;
        return;
    }
    for(k = parent->child; k->next != NULL; k = k->next)
        ;
    k->next = child;
}

void ans_free(ans_t *a) {
    ans_t *next;

    for(; a != NULL; a = next) {
        next = a->next;
        ans_free(a->child);
        free(a->text);
        ast_Cleanup(a->tree);
        ast_Cleanup(a->lo);
        ast_Cleanup(a->hi);
        free(a);
    }
}
