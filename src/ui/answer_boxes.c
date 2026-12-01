#include "answer_boxes.h"

#include "render/ast_boxes.h"
#include "render/draw.h"

static bool failed; /* layout_build clears layout_oom, so a lost child is noted here */

static box_t *build(const ans_t *a) {
    box_t *b = NULL;
    const ans_t *k;
    bool was;

    switch(a->kind) {
    case ANS_TEXT:
        return layout_text(a->text, a->level);
    case ANS_SPACE:
        return layout_space(a->units * SPACE_BINARY);
    case ANS_EXPR:
        was = a->decimal ? layout_decimal(true) : false;
        b = layout_build(a->tree, &draw_font);
        if(a->decimal)
            layout_decimal(was);
        return b;
    case ANS_SUM:
        return layout_sum(a->tree, a->var, a->lo, a->hi, &draw_font);
    case ANS_ROW:
    case ANS_COL:
    case ANS_SUB:
    case ANS_PARENS:
        b = layout_box(a->kind == ANS_ROW ? BOX_ROW : a->kind == ANS_COL ? BOX_COL : a->kind == ANS_SUB ? BOX_SUB : BOX_PARENS, a->level);
        for(k = a->child; k != NULL; k = k->next) {
            box_t *c = build(k);

            if(c == NULL)
                failed = true;
            layout_add(b, c);
        }
        return b;
    }
    return NULL;
}

box_t *ans_boxes(const ans_t *a) {
    box_t *b;

    if(a == NULL) {
        ans_oom(true);
        return NULL;
    }
    layout_oom(true);
    failed = false;
    b = build(a);
    if(b == NULL)
        failed = true;
    if(b != NULL && a->kind != ANS_TEXT && a->kind != ANS_SPACE && a->kind != ANS_EXPR && a->kind != ANS_SUM)
        layout_finish(b, &draw_font);
    if(ans_oom(true) | layout_oom(true) | failed) {
        layout_free(b);
        return NULL;
    }
    return b;
}
