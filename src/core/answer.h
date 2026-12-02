#ifndef FLUXION_CORE_ANSWER_H
#define FLUXION_CORE_ANSWER_H

/*
    what a command hands over as its answer: rows and columns of text, gaps and
    expression trees, with no font in it. the shell lays it out (shell/answer_boxes.c)
    like layout_box / layout_add do for a box, same shape, so a command reads the same.
    ans_add takes the child (freed when the parent is NULL), NULL children are ignored. an allocation that failed
    shows in ans_oom
*/

#include <stdbool.h>
#include "engine/ast.h"

typedef enum {
    ANS_TEXT,  /* text, level 0 normal or 1 small */
    ANS_SPACE, /* a gap, units of the space each side of a + */
    ANS_ROW,   /* children side by side */
    ANS_COL,   /* children stacked, right aligned */
    ANS_EXPR,  /* an expression tree, decimal = numbers as decimals */
    ANS_SUB,   /* base, then ->next the subscript, lowered */
    ANS_PARENS, /* brackets grown to the child's height */
    ANS_SUM    /* sigma of tree, var = lo up to hi (the limits are lo and hi) */
} ans_kind_t;

typedef struct ans {
    ans_kind_t kind;
    unsigned char level;
    bool decimal;
    int units;
    char *text;
    pcas_ast_t *tree, *lo, *hi;
    Symbol var;
    struct ans *child, *next;
} ans_t;

ans_t *ans_row(unsigned char level); /* level 1 is the small size, like layout_box */
ans_t *ans_col(unsigned char level);
ans_t *ans_sub(void);
ans_t *ans_parens(void);
ans_t *ans_sum(pcas_ast_t *body, Symbol var, pcas_ast_t *lo, pcas_ast_t *hi); /* takes the three trees */
ans_t *ans_text(const char *text, unsigned char level);
ans_t *ans_space(int units);
ans_t *ans_expr(pcas_ast_t *tree, bool decimal); /* takes the tree */
void ans_add(ans_t *parent, ans_t *child);
void ans_free(ans_t *a);
bool ans_oom(bool clear);

#endif
