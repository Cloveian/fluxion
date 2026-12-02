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

box_t *entry_in(int i) {
    int s = slot_of(history[i].id);

    return s >= 0 ? box_cache[s].in : NULL;
}

box_t *entry_out(int i) {
    int s = slot_of(history[i].id);

    return s >= 0 ? box_cache[s].out : NULL;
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
        if(getenv("FLX_ANSWER") != NULL) /* the answer as engine text, a line each, for tools/fuzz.py */
            print_answer(box_cache[s].out, e->message);
#endif
    } else {
        /* back from the store, just the two rows. drawn from them the way browsing does it */
        box_cache[s].in = ed_load(&core.view, e->row, true) ? ed_layout(&core.view, &draw_font, false) : NULL;
        box_cache[s].out = ed_load(&core.view, e->out_row, true) ? ed_layout(&core.view, &draw_font, false) : NULL;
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
