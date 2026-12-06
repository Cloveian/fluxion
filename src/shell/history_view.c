#include "history_view.h"
#include "answer_boxes.h"
#include "core/core.h"
#include "core/history.h"
#include "core/host.h"
#include "render/draw.h"

#include <stdio.h>
#include <stdlib.h>

static struct { unsigned id; box_t *in, *out; } box_cache[HISTORY_MAX]; /* id 0 is a free slot */
static box_t *pending_out; /* what host_answer laid out, for the entry that comes next */

static int slot_of(unsigned id) {
    int i;

    for(i = 0; i < HISTORY_MAX; i++)
        if(box_cache[i].id == id)
            return i;
    return -1;
}

/* boxes missing but there's a row get laid out again. a stacked answer has no row so it stays cached */
box_t *entry_in(int i) {
    int s = slot_of(history[i].id);

    if(s < 0)
        return NULL;
    if(box_cache[s].in == NULL && history[i].row != NULL)
        box_cache[s].in = ed_row_layout(history[i].row, &draw_font);
    return box_cache[s].in;
}

box_t *entry_out(int i) {
    int s = slot_of(history[i].id);

    if(s < 0)
        return NULL;
    if(box_cache[s].out == NULL && history[i].out_row != NULL)
        box_cache[s].out = ed_row_layout(history[i].out_row, &draw_font);
    return box_cache[s].out;
}

/* the boxes e can draw again from its rows go, the desktop keeps all of them */
static void drop(const entry_t *e) {
#ifdef HISTORY_LEAN
    int s = slot_of(e->id);

    if(s < 0)
        return;
    if(e->row != NULL) {
        layout_free(box_cache[s].in);
        box_cache[s].in = NULL;
    }
    if(e->out_row != NULL) {
        layout_free(box_cache[s].out);
        box_cache[s].out = NULL;
    }
#else
    (void)e;
#endif
}

void entry_drop(int i) {
    drop(&history[i]);
}

#ifdef COMPILE_PC
static void print_line(const box_t *b) {
    ed_row_t *r = ed_from_box(b);
    char *s = r != NULL ? ed_row_to_engine(r) : NULL;

    printf("answer: %s\n", s != NULL ? s : "?");
    free(s);
    ed_row_free(r);
}

static void print_answer(const box_t *out, const char *message) {
    const box_t *c;

    if(out == NULL)
        printf("message: %s\n", message != NULL ? message : "");
    else if(out->kind == BOX_COL)
        for(c = out->child; c != NULL; c = c->next)
            print_line(c);
    else
        print_line(out);
}
#endif

bool host_answer(const ans_t *a, ed_row_t **row) {
    box_t *out = ans_boxes(a);

    layout_free(pending_out);
    pending_out = out;
    *row = NULL;
    if(out == NULL)
        return false;
    /* a stacked answer (asym) has no one-line editor form, so it can't be
       browsed into or saved. it just goes when the app does */
    if(out->kind != BOX_COL)
        *row = ed_from_box(out);
    return true;
}

void host_entry_added(const entry_t *e, const editor_t *line) {
    int s = slot_of(0);

    if(s < 0) {
        layout_free(pending_out);
        pending_out = NULL;
        return;
    }
    box_cache[s].id = e->id;
    if(line != NULL) {
        box_cache[s].in = ed_layout(line, &draw_font, false);
        box_cache[s].out = pending_out;
        pending_out = NULL;
#ifdef COMPILE_PC
        if(getenv("FLX_ANSWER") != NULL) { /* the answer as engine text, a line each, for tools/fuzz.py */
            if(box_cache[s].out == NULL && e->out_row != NULL) { /* an answer from before (history_again) has the row only */
                char *t = ed_row_to_engine(e->out_row);

                printf("answer: %s\n", t != NULL ? t : "?");
                free(t);
            } else {
                print_answer(box_cache[s].out, e->message);
            }
        }
#endif
        drop(e);
    }
}

void host_entry_gone(unsigned id) {
    int s = slot_of(id);

    if(s < 0)
        return;
    layout_free(box_cache[s].in);
    layout_free(box_cache[s].out);
    box_cache[s].id = 0;
    box_cache[s].in = NULL;
    box_cache[s].out = NULL;
}
