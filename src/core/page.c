#include "page.h"
#include "editor/editor.h"

#define PAGE_DEPTH  4

typedef struct {
    const page_t *page;
    int sel, top;
} open_t;

static open_t stack[PAGE_DEPTH];
static int depth;
static int shown_rows = 1;  /* rows that fit last time it was drawn, for paging */

static bool is_header(const page_t *pg, int i) {
    return pg->header != NULL && pg->header(i);
}

bool page_is_header(int i) {
    return is_header(stack[depth - 1].page, i);
}

/* nearest real row from i going dir, or the other way if that runs off the end.
   for paging, which clamps instead of wrapping */
static int settle(const page_t *pg, int i, int dir) {
    int k;

    for(k = i; k >= 0 && k < pg->count; k += dir)
        if(!is_header(pg, k))
            return k;
    for(k = i; k >= 0 && k < pg->count; k -= dir)
        if(!is_header(pg, k))
            return k;
    return i;   /* nothing but headers, nowhere to go */
}

/* one real row up or down, wrapping round like before */
static int step(const page_t *pg, int i, int dir) {
    int n = pg->count, k;

    for(k = 0; k < n; k++) {
        i = (i + dir + n) % n;
        if(!is_header(pg, i))
            break;
    }
    return i;
}

void page_open(const page_t *page) {
    if(depth == PAGE_DEPTH)
        return;     /* 4 deep is already silly lol */
    stack[depth].page = page;
    stack[depth].sel = settle(page, 0, 1);
    stack[depth].top = 0;
    depth++;
}

void page_close(void) {
    if(depth > 0)
        depth--;
}

void page_reset(void) {
    if(depth == 0)
        return;
    stack[depth - 1].sel = settle(stack[depth - 1].page, 0, 1);
    stack[depth - 1].top = 0;
}

bool page_is_open(void) {
    return depth > 0;
}

const char *const *page_softkeys(void) {
    return stack[depth - 1].page->softkeys;
}

static char lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

bool page_act(action_t a) {
    open_t *o = &stack[depth - 1];
    int n = o->page->count;

    if(a.op == A_CHAR && ((lower((char)a.n) >= 'a' && lower((char)a.n) <= 'z') || a.n == CH_THETA)) {
        /* next row starting with it after the current one, so pressing the
           letter again walks through them (like the TI's catalog) */
        int i;

        for(i = 1; i <= n; i++) {
            int k = (o->sel + i) % n;
            const char *s = o->page->label(k);

            if(!is_header(o->page, k) && lower(s[0]) == lower((char)a.n)) {
                o->sel = k;
                break;
            }
        }
        return true;
    }

    switch(a.op) {
    case A_UP:    o->sel = step(o->page, o->sel, -1); break;
    case A_DOWN:  o->sel = step(o->page, o->sel, 1); break;
    case A_LEFT:  /* a page at a time */
        if(o->page->turn != NULL && o->page->turn(-1))
            break;
        if(o->page->adjust != NULL && !is_header(o->page, o->sel) && o->page->adjust(o->sel, -1))
            break;
        o->sel = settle(o->page, o->sel > shown_rows ? o->sel - shown_rows : 0, -1);
        break;
    case A_RIGHT:
        if(o->page->turn != NULL && o->page->turn(1))
            break;
        if(o->page->adjust != NULL && !is_header(o->page, o->sel) && o->page->adjust(o->sel, 1))
            break;
        o->sel = settle(o->page, o->sel + shown_rows < n - 1 ? o->sel + shown_rows : n - 1, 1);
        break;
    case A_SELECT_RIGHT:
        if(o->page->more == NULL)
            return false;   /* plain right instead */
        if(n > 0 && !is_header(o->page, o->sel))
            o->page->more(o->sel);  /* a refusal stays put, not a page turn */
        break;
    case A_PICK:
        if(a.n < 0 || a.n >= n || is_header(o->page, a.n))
            break;
        if(o->sel != a.n) {
            o->sel = a.n;
            break;
        }
        a.op = A_ENTER;
        return page_act(a);
    case A_ENTER:
        if(is_header(o->page, o->sel))
            break;
        if(o->page->pick != NULL && o->page->pick(o->sel))
            page_close();
        else if(o->sel >= o->page->count)  /* it deleted the bottom row */
            o->sel = o->page->count - 1;
        break;
    case A_CLEAR: case A_ESC:
        page_close();
        break;
    case A_SOFT:
        if(o->page->jump != NULL) {
            int row = o->page->jump(a.n);

            if(row >= 0 && row < n) {
                o->sel = row;
                /* section starts at the top, its header with it */
                o->top = row > 0 && is_header(o->page, row - 1) ? row - 1 : row;
            }
        }
        break;
    default:
        return false;
    }
    return true;
}

const page_t *page_current(void) { return stack[depth - 1].page; }
int page_sel(void) { return stack[depth - 1].sel; }
int page_top(void) { return stack[depth - 1].top; }
void page_set_top(int top) { stack[depth - 1].top = top; }
void page_set_shown(int rows) { shown_rows = rows; }
