#include "core/history.h"
#include "core/core.h"
#include "core/host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef COMPILE_PC
#include "engine/cas/cas.h"
#endif

entry_t history[HISTORY_MAX];
int history_len;

unsigned long history_key;

static unsigned next_id;
static bool capturing;
static ed_row_t *held_out;
static const char *held_message;

static void entry_free(entry_t *h) {
    host_entry_gone(h->id);
    ed_row_free(h->row);
    ed_row_free(h->out_row);
}

void history_capture(bool on) {
    capturing = on;
    ed_row_free(held_out);
    held_out = NULL;
    held_message = NULL;
}

ed_row_t *history_captured(const char **message) {
    ed_row_t *r = held_out;

    *message = held_message;
    held_out = NULL;
    return r;
}

/* line is what the shell lays the input out from, NULL when it's from the store */
static void add(ed_row_t *row, ed_row_t *out_row, const char *message, unsigned long ms, const editor_t *line) {
    entry_t *h;

    if(capturing) {
        ed_row_free(held_out);
        ed_row_free(row);
        held_out = out_row;
        held_message = message;
        return;
    }
    if(history_len == HISTORY_MAX) {
        entry_free(&history[0]);
        memmove(&history[0], &history[1], (HISTORY_MAX - 1) * sizeof(entry_t));
        history_len--;
        if(core.cleared > 0)
            core.cleared--;
    }
#ifdef COMPILE_PC
    if(line != NULL && getenv("FLX_WORK") != NULL) /* for fitting the cost estimate */
        fprintf(stderr, "work %lu ms %lu\n", pcas_work, ms);
#endif
    h = &history[history_len++];
    h->row = row;
    h->out_row = out_row;
    h->message = message;
    h->ms = ms;
    h->id = ++next_id;
    h->key = line != NULL ? history_key : 0;
    host_entry_added(h, line);
}

bool history_again(unsigned long key) {
    int i;

    for(i = history_len - 1; key != 0 && i >= 0; i--)
        if(history[i].key == key && history[i].out_row != NULL) {
            history_add(ed_copy_line(core.running), ed_row_copy(history[i].out_row), NULL, 0);
            return true;
        }
    return false;
}

/* always called while the editor in core.running still has the line that was run */
void history_add(ed_row_t *row, ed_row_t *out_row, const char *message, unsigned long ms) {
    add(row, out_row, message, ms, core.running);
}

void history_pop(void) {
    entry_free(&history[--history_len]);
    if(core.cleared > history_len)
        core.cleared = history_len;
}

/*
    the history between runs (host_store_*): a format byte, then for every
    entry that has an answer its input row and answer row. capped, the oldest go
    first. saved on the way out, so a crash loses the session, which is fine
*/
#define HISTORY_SLOT "FLXHIST"
#ifdef HISTORY_LEAN
#define HISTORY_SAVE_MAX (3 * 1024) /* both are malloced and the heap is ~16 KB */
#define ENTRY_MAX 512
#else
#define HISTORY_SAVE_MAX (12 * 1024)
#define ENTRY_MAX 1024  /* one entry, bigger ones just don't get kept */
#endif

void history_save(void) {
    unsigned char *buf = malloc(HISTORY_SAVE_MAX), *tmp = malloc(ENTRY_MAX);
    size_t size[HISTORY_MAX], total = 1, at = 1;
    int i, first = 0;

    if(buf == NULL || tmp == NULL) {
        free(buf);
        free(tmp);
        return;
    }
    /* sizes first so the cut comes off the old end, not the new */
    for(i = 0; i < history_len; i++) {
        size_t a = 0, b = 0;

        if(history[i].row != NULL && history[i].out_row != NULL) {
            a = ed_row_save(history[i].row, tmp, ENTRY_MAX);
            b = a > 0 ? ed_row_save(history[i].out_row, tmp, ENTRY_MAX - a) : 0;
        }
        size[i] = a > 0 && b > 0 ? a + b : 0;
    }
    for(i = history_len - 1; i >= 0; i--) {
        if(total + size[i] > HISTORY_SAVE_MAX)
            break;
        total += size[i];
        first = i;
    }
    buf[0] = ED_FORMAT;
    for(i = first; i < history_len; i++) {
        if(size[i] == 0)
            continue;
        at += ed_row_save(history[i].row, buf + at, HISTORY_SAVE_MAX - at);
        at += ed_row_save(history[i].out_row, buf + at, HISTORY_SAVE_MAX - at);
    }
    host_store_save(HISTORY_SLOT, buf, at);
    free(buf);
    free(tmp);
}

void history_load(void) {
    unsigned char *buf = malloc(HISTORY_SAVE_MAX);
    size_t n, at = 1;

    if(buf == NULL)
        return;
    n = host_store_load(HISTORY_SLOT, buf, HISTORY_SAVE_MAX);
    if(n < 1 || n > HISTORY_SAVE_MAX || buf[0] != ED_FORMAT) {
        free(buf);
        return;
    }
    while(at < n) {
        size_t used = 0;
        ed_row_t *row = ed_row_load(buf + at, n - at, &used), *out;

        if(row == NULL)
            break;
        at += used;
        out = ed_row_load(buf + at, n - at, &used);
        if(out == NULL) {
            ed_row_free(row);
            break;
        }
        at += used;
        /* an answer row that won't load into the editor shows as lost */
        add(row, out, ed_load(&core.view, out, true) ? NULL : "(lost)", 0, NULL);
    }
    free(buf);
}

void history_clear(void) {
    while(history_len > 0)
        entry_free(&history[--history_len]);
    core.hist = -1;
    core.cleared = 0;
    core.browsing = false;
}

/* the row that's highlighted */
static const ed_row_t *hist_row(void) {
    return core.hist_out ? history[core.hist].out_row : history[core.hist].row;
}

const ed_row_t *last_answer(void) {
    int i;

    for(i = history_len - 1; i >= 0; i--)
        if(history[i].out_row != NULL)
            return history[i].out_row;
    return NULL;
}

void history_open(void) {
    if(history_len == 0)
        return;
    core.hist = history_len - 1;
    core.hist_out = history[core.hist].out_row != NULL;
    core.browsing = false;
}

/* one step up / down through answer, input, answer before... */
static void hist_up(void) {
    if(core.hist_out) {
        core.hist_out = false;
    } else if(core.hist > 0) {
        core.hist--;
        core.hist_out = history[core.hist].out_row != NULL;
    }
}

static void hist_down(void) {
    if(!core.hist_out && history[core.hist].out_row != NULL) {
        core.hist_out = true;
    } else if(core.hist < history_len - 1) {
        core.hist++;
        core.hist_out = false;
    } else {
        core.hist = -1;  /* past the newest, back to typing */
    }
}

/* what enter and copy take, just the selected part when browsing, else the whole thing */
static ed_row_t *hist_take(void) {
    if(core.browsing)
        return ed_has_selection(&core.view) ? ed_copy(&core.view) : ed_copy_line(&core.view);
    return ed_row_copy(hist_row());
}

/* goes back to the input line and gets handled there like normal when it isn't used up */
bool history_act(action_t a) {
    if(a.op == A_COPY) {
        ed_row_t *copy = hist_take();

        if(copy != NULL) {
            ed_row_free(core.clipboard);
            core.clipboard = copy;
        }
        return true;
    }

    if(core.browsing) {
        switch(a.op) {
        case A_SELECT_LEFT:  ed_select_left(&core.view); return true;
        case A_SELECT_RIGHT: ed_select_right(&core.view); return true;
        case A_LEFT:
            if(ed_has_selection(&core.view))
                ed_deselect(&core.view, true);
            else
                ed_left(&core.view);
            return true;
        case A_RIGHT:
            if(ed_has_selection(&core.view))
                ed_deselect(&core.view, false);
            else
                ed_right(&core.view);
            return true;
        case A_UP:
            if(!ed_up(&core.view)) {
                core.browsing = false;
                hist_up();
            }
            return true;
        case A_DOWN:
            if(!ed_down(&core.view)) {
                core.browsing = false;
                hist_down();
            }
            return true;
        case A_CLEAR: case A_ESC:
            core.browsing = false;   /* back to the whole thing highlighted */
            return true;
        default:
            break;
        }
    } else {
        bool left = a.op == A_LEFT || a.op == A_SELECT_LEFT;

        switch(a.op) {
        case A_UP:    hist_up(); return true;
        case A_DOWN:  hist_down(); return true;
        case A_LEFT: case A_SELECT_LEFT:
        case A_RIGHT: case A_SELECT_RIGHT:
            /* inside it, the cursor coming in from that side */
            if(hist_row() != NULL && ed_load(&core.view, hist_row(), left))
                core.browsing = true;
            return true;
        case A_CLEAR: case A_ESC:
            core.hist = -1;
            return true;
        default:
            break;
        }
    }

    if(a.op == A_ENTER) {
        ed_row_t *row = hist_take();

        /* into the line at the cursor, like the nspire */
        if(row != NULL) {
            will_edit(false);
            ed_paste(&core.ed, row);
            ed_row_free(row);
        }
        core.hist = -1;
        core.browsing = false;
        return true;
    }

    core.menu_from = a.op == A_SOFT || a.op == A_MENU ? core.hist : -1;
    core.hist = -1;
    core.browsing = false;
    return false;
}
