#include "editor.h"
#include "engine/flx_features.h"
#include "render/draw.h"
#include "render/ast_boxes.h"

#include <stdlib.h>
#include <string.h>

struct ed_node {
    ed_kind_t kind;
    char ch; /* ED_CHAR */
    char name[13]; /* discriminant, the longest command */
    int slots;
    ed_row_t *slot[4];
    ed_row_t *in;   /* the row this node lives in */
};

struct ed_row {
    ed_node_t **items;
    int len, cap;
    ed_node_t *parent;  /* template this row is a slot of, NULL at the root */
    int parent_slot;
};

/* rows and nodes */

/* the templates with more than 2 slots, in typing order */
/* main is the slot a selection goes in, enter where the cursor lands. the var slots start out as the usual letter (see ed_insert) */
/* a limit is lim x->to (body), a sum is the sigma with k = lo under it, hi over it, then the body */
enum { INT_LO, INT_HI, INT_BODY, INT_VAR };
enum { LIM_VAR, LIM_TO, LIM_BODY };
enum { SUM_VAR, SUM_LO, SUM_HI, SUM_BODY };
enum { DER_BODY, DER_AT };
enum { NCR_N, NCR_R };

static const struct { const char *name; int slots, main, enter; signed char var_slot; char var; signed char call[4]; } tmpls[] = {
    { "integral", 4, INT_BODY, INT_BODY, INT_VAR, 'x', { INT_BODY, INT_VAR, INT_LO, INT_HI } }, /* with both limits empty it's an antiderivative */
    { "limit", 3, LIM_BODY, LIM_BODY, LIM_VAR, 'x', { LIM_BODY, LIM_VAR, LIM_TO, -1 } },
    { "sum", 4, SUM_BODY, SUM_BODY, SUM_VAR, 'k', { SUM_BODY, SUM_VAR, SUM_LO, SUM_HI } },
    { "product", 4, SUM_BODY, SUM_BODY, SUM_VAR, 'k', { SUM_BODY, SUM_VAR, SUM_LO, SUM_HI } },
    { "ncr", 2, NCR_N, NCR_N, -1, 0, { NCR_N, NCR_R, -1, -1 } }, /* n over r in brackets */
    { "derivat", 2, DER_BODY, DER_BODY, -1, 0, { -1, -1, -1, -1 } } /* d/dx at a point */
};

static int tmpl_index(const char *name) {
    unsigned i;

    for(i = 0; name != NULL && i < sizeof tmpls / sizeof tmpls[0]; i++)
        if(strcmp(name, tmpls[i].name) == 0)
            return (int)i;
    return -1;
}

static int slot_count(ed_kind_t kind, const char *name) {
    switch(kind) {
    case ED_CHAR:
        return 0;
    case ED_FRAC: case ED_NROOT: case ED_LOGB:
        return 2;
    case ED_TMPL: {
        int t = tmpl_index(name);

        return t < 0 ? 0 : tmpls[t].slots;
    }
    default:
        return 1;
    }
}

static ed_row_t *row_new(ed_node_t *parent, int slot) {
    ed_row_t *r = calloc(1, sizeof(ed_row_t));

    if(r != NULL) {
        r->parent = parent;
        r->parent_slot = slot;
    }
    return r;
}

static void row_free(ed_row_t *r);

static void node_free(ed_node_t *n) {
    int i;

    for(i = 0; i < n->slots; i++)
        row_free(n->slot[i]);
    free(n);
}

static void row_free(ed_row_t *r) {
    int i;

    if(r == NULL)
        return;
    for(i = 0; i < r->len; i++)
        node_free(r->items[i]);
    free(r->items);
    free(r);
}

static ed_node_t *node_new(ed_kind_t kind, char ch, const char *name) {
    ed_node_t *n = calloc(1, sizeof(ed_node_t));
    int i;

    if(n == NULL)
        return NULL;

    n->kind = kind;
    n->ch = ch;
    if(name != NULL)
        strncpy(n->name, name, sizeof n->name - 1);

    n->slots = slot_count(kind, n->name);
    if(kind == ED_TMPL && n->slots == 0) {
        free(n);
        return NULL;
    }
    for(i = 0; i < n->slots; i++) {
        n->slot[i] = row_new(n, i);
        if(n->slot[i] == NULL) {
            node_free(n);
            return NULL;
        }
    }
    return n;
}

static bool row_insert(ed_row_t *r, int pos, ed_node_t *n) {
    if(r->len == r->cap) {
        int cap = r->cap ? r->cap * 2 : 8;
        ed_node_t **items = realloc(r->items, cap * sizeof(ed_node_t *));

        if(items == NULL)
            return false;
        r->items = items;
        r->cap = cap;
    }

    memmove(&r->items[pos + 1], &r->items[pos], (r->len - pos) * sizeof(ed_node_t *));
    r->items[pos] = n;
    r->len++;
    n->in = r;
    return true;
}

static ed_node_t *row_remove(ed_row_t *r, int pos) {
    ed_node_t *n = r->items[pos];

    memmove(&r->items[pos], &r->items[pos + 1], (r->len - pos - 1) * sizeof(ed_node_t *));
    r->len--;
    return n;
}

static int index_of(const ed_node_t *n) {
    int i;

    for(i = 0; i < n->in->len; i++)
        if(n->in->items[i] == n)
            return i;
    return -1;
}

/* the slot a selection goes in, and what unwrapping keeps */
static int main_index(const ed_node_t *n) {
    if(n->kind == ED_NROOT || n->kind == ED_LOGB)
        return 1;
    if(n->kind == ED_TMPL)
        return tmpls[tmpl_index(n->name)].main;
    return 0;
}

static bool all_empty(const ed_node_t *n) {
    int i;

    for(i = 0; i < n->slots; i++)
        if(n->slot[i]->len > 0)
            return false;
    return true;
}

/* copies. mark is a row in the source; *marked gets its copy (how the undo steps
   know where the cursor was) */

static ed_row_t *row_copy(const ed_row_t *src, int from, int to, ed_node_t *parent, int slot,
                          const ed_row_t *mark, ed_row_t **marked);

static ed_node_t *node_copy(const ed_node_t *src, const ed_row_t *mark, ed_row_t **marked) {
    ed_node_t *n = calloc(1, sizeof(ed_node_t));
    int i;

    if(n == NULL)
        return NULL;
    n->kind = src->kind;
    n->ch = src->ch;
    memcpy(n->name, src->name, sizeof n->name);

    for(i = 0; i < src->slots; i++) {
        n->slot[i] = row_copy(src->slot[i], 0, src->slot[i]->len, n, i, mark, marked);
        if(n->slot[i] == NULL) {
            node_free(n);
            return NULL;
        }
        n->slots++;     /* only counts the slots that made it, for node_free */
    }
    return n;
}

static ed_row_t *row_copy(const ed_row_t *src, int from, int to, ed_node_t *parent, int slot,
                          const ed_row_t *mark, ed_row_t **marked) {
    ed_row_t *r = row_new(parent, slot);
    int i;

    if(r == NULL)
        return NULL;
    if(src == mark)
        *marked = r;

    for(i = from; i < to; i++) {
        ed_node_t *n = node_copy(src->items[i], mark, marked);

        if(n == NULL || !row_insert(r, r->len, n)) {
            if(n != NULL)
                node_free(n);
            row_free(r);
            return NULL;
        }
    }
    return r;
}

/* the editor itself */

bool ed_init(editor_t *ed) {
    ed->root = row_new(NULL, 0);
    ed->row = ed->root;
    ed->pos = 0;
    ed->anchor = -1;
    ed->undo_len = 0;
#ifdef ED_REDO
    ed->redo_len = 0;
#endif
    return ed->root != NULL;
}

void ed_free(editor_t *ed) {
    row_free(ed->root);
    ed->root = ed->row = NULL;
    while(ed->undo_len > 0)
        row_free(ed->undo[--ed->undo_len].root);
#ifdef ED_REDO
    while(ed->redo_len > 0)
        row_free(ed->redo[--ed->redo_len].root);
#endif
}

void ed_clear(editor_t *ed) {
    ed_row_t *root = row_new(NULL, 0);

    if(root == NULL)
        return;
    row_free(ed->root);
    ed->root = ed->row = root;
    ed->pos = 0;
    ed->anchor = -1;
}

bool ed_is_empty(const editor_t *ed) {
    return ed->root->len == 0;
}

static void enter_first(editor_t *ed, ed_node_t *n) {
    ed->row = n->slot[0];
    ed->pos = 0;
}

static void enter_last(editor_t *ed, ed_node_t *n) {
    ed->row = n->slot[n->slots - 1];
    ed->pos = ed->row->len;
}

static void before(editor_t *ed, ed_node_t *n) {
    ed->row = n->in;
    ed->pos = index_of(n);
}

static void after(editor_t *ed, ed_node_t *n) {
    ed->row = n->in;
    ed->pos = index_of(n) + 1;
}

/* the selection is items [sel_start, sel_end) of ed->row */
static int sel_start(const editor_t *ed) {
    return ed->anchor < ed->pos ? ed->anchor : ed->pos;
}

static int sel_end(const editor_t *ed) {
    return ed->anchor > ed->pos ? ed->anchor : ed->pos;
}

/* typing */

/* a ( before pos in r that nothing's closed yet, so a typed ) has something to close */
static bool open_before(const ed_row_t *r, int pos) {
    int i, depth = 0;

    for(i = 0; i < pos; i++) {
        if(r->items[i]->kind != ED_CHAR)
            continue;
        if(r->items[i]->ch == '(')
            depth++;
        else if(r->items[i]->ch == ')' && depth > 0)
            depth--;
    }
    return depth > 0;
}

bool ed_insert_char(editor_t *ed, char c) {
    ed_node_t *n;

    /* with a selection ( still goes around it, as a pair */
    if(c == '(' && ed_has_selection(ed))
        return ed_insert(ed, ED_PARENS, NULL);

    /* a ( is just a character now, its ) is a ghost at the end of the row till
       you type a real one (see lay_group), and that's just a character too */
    if(c == ')')
        ed_deselect(ed, false);
    if(c == ')' && !open_before(ed->row, ed->pos)) {
        /* nothing open here: ) steps out of the template brackets your in */
        ed_row_t *r;

        for(r = ed->row; r->parent != NULL; r = r->parent->in) {
            if(r->parent->kind == ED_PARENS || r->parent->kind == ED_FUNC || r->parent->kind == ED_LOGB) {
                after(ed, r->parent);
                return true;
            }
        }
        return false;
    }

    /* < then = is the one sign, like the key */
    if(c == '=' && !ed_has_selection(ed) && ed->pos > 0 && ed->row->items[ed->pos - 1]->kind == ED_CHAR
       && (ed->row->items[ed->pos - 1]->ch == '<' || ed->row->items[ed->pos - 1]->ch == '>')) {
        ed_node_t *prev = ed->row->items[ed->pos - 1];

        prev->ch = prev->ch == '<' ? CH_LE : CH_GE;
        return true;
    }

    /* capitals stay capitals on screen but they're the same variable (nspire is
       case insensitive too), see put_char */
    ed_erase_selection(ed);
    n = node_new(ED_CHAR, c, NULL);
    if(n == NULL || !row_insert(ed->row, ed->pos, n)) {
        free(n);
        return false;
    }
    ed->pos++;
    return true;
}

/* the selection moves into n's main slot (the bottom of a root, the argument of
   log_b), then the cursor goes to the first slot still empty or after n */
static void wrap(editor_t *ed, ed_node_t *n) {
    ed_row_t *into = n->slot[main_index(n)];
    int from = sel_start(ed), to = sel_end(ed), i;

    for(i = from; i < to; i++)
        row_insert(into, into->len, row_remove(ed->row, from));  /* can't fail, see below */
    ed->pos = from;
    ed->anchor = -1;

    for(i = 0; i < n->slots; i++) {
        if(n->slot[i]->len == 0) {
            ed->row = n->slot[i];
            ed->pos = 0;
            return;
        }
    }
}

/* where the term ending at pos starts: back to a + - = , or a ( that's still
   open, hopping over whole (...) groups on the way. a stray ) with no ( stops
   it too, it'd be a mess on top of a fraction */
static int term_start(const ed_row_t *r, int pos) {
    int depth = 0, safe = pos;

    /* 2* then a fraction, the term isn't done yet so theres nothing to pull */
    if(pos > 0 && r->items[pos - 1]->kind == ED_CHAR && (r->items[pos - 1]->ch == ED_TIMES
       || r->items[pos - 1]->ch == ED_DIVIDE || r->items[pos - 1]->ch == ED_NEG))
        return pos;

    for(; pos > 0; pos--) {
        const ed_node_t *n = r->items[pos - 1];

        if(n->kind == ED_CHAR) {
            char c = n->ch;

            if(c == ')') {
                depth++;
            } else if(c == '(') {
                if(depth == 0)
                    break;
                depth--;
            } else if(depth == 0 && (c == ED_PLUS || c == ED_SUB || c == '=' || c == ',' || c == '<'
                                     || c == '>' || c == CH_LE || c == CH_GE || c == CH_NE || c == CH_STO)) {
                break;
            }
        }
        if(depth == 0)
            safe = pos - 1;
    }
    return safe;
}

/* a new template's letter slots start out as x (dx, the limit's x) or k */
static bool tmpl_defaults(ed_node_t *n) {
    int t = n->kind == ED_TMPL ? tmpl_index(n->name) : -1;
    ed_node_t *c;

    if(t < 0 || tmpls[t].var_slot < 0)
        return true;
    c = node_new(ED_CHAR, tmpls[t].var, NULL);
    if(c == NULL)
        return false;
    if(!row_insert(n->slot[(int)tmpls[t].var_slot], 0, c)) {
        node_free(c);
        return false;
    }
    return true;
}

bool ed_insert(editor_t *ed, ed_kind_t kind, const char *name) {
    ed_node_t *n;

    if(kind == ED_CHAR)
        return false;

    /* 5+9 then a fraction: the 9 goes on top and you're in the bottom, like the
       TI and the nspire. done by selecting it, the selection already goes on top */
    if(kind == ED_FRAC && !ed_has_selection(ed)) {
        int from = term_start(ed->row, ed->pos);

        if(from < ed->pos)
            ed->anchor = from;
    }

    /* x+1 selected, then ^: (x+1)^ */
    if(kind == ED_POW && ed_has_selection(ed) && sel_end(ed) - sel_start(ed) > 1) {
        if(!ed_insert(ed, ED_PARENS, NULL))
            return false;
    }
    if(kind == ED_POW)
        ed_deselect(ed, false);

    n = node_new(kind, 0, name);
    if(n == NULL)
        return false;
    if(!tmpl_defaults(n)) {
        node_free(n);
        return false;
    }

    if(ed_has_selection(ed)) {
        /* the wrapped slot needs room for every selected item first, so wrap()
           can't run out of memory halfway */
        ed_row_t *into = n->slot[main_index(n)];
        int need = sel_end(ed) - sel_start(ed);
        ed_node_t **items = malloc(need * sizeof(ed_node_t *));

        if(items == NULL || !row_insert(ed->row, sel_end(ed), n)) {
            free(items);
            node_free(n);
            return false;
        }
        into->items = items;
        into->cap = need;
        wrap(ed, n);
        if(ed->row == n->in)
            after(ed, n);
        return true;
    }

    if(!row_insert(ed->row, ed->pos, n)) {
        node_free(n);
        return false;
    }

    if(kind == ED_TMPL) {
        ed->row = n->slot[tmpls[tmpl_index(n->name)].enter];
        ed->pos = 0;
    } else {
        enter_first(ed, n);
    }
    return true;
}

bool ed_insert_call(editor_t *ed, const char *name, const ed_row_t *const *args, int n) {
    int t = tmpl_index(name), i, slots = 0;
    ed_node_t *node;

    if(t < 0 || n < 1)
        return false;
    for(i = 0; i < 4; i++)
        slots += tmpls[t].call[i] >= 0;
    if(n > slots || (n < slots && strcmp(name, "integral") != 0))
        return false;
    node = node_new(ED_TMPL, 0, name);
    if(node == NULL || !row_insert(ed->row, ed->pos, node)) {
        if(node != NULL)
            node_free(node);
        return false;
    }
    for(i = 0; i < n; i++) {
        int s = tmpls[t].call[i];
        ed_row_t *copy = row_copy(args[i], 0, args[i]->len, node, s, NULL, NULL);

        if(copy == NULL) {
            node_free(row_remove(ed->row, index_of(node))); /* nothing half filled stays */
            return false;
        }
        row_free(node->slot[s]);
        node->slot[s] = copy;
    }
    after(ed, node);
    ed->anchor = -1;
    return true;
}

/* a template's boxes in the order they get filled: the call order for the templates that have one (body, letter, lower, upper), else left to right */
static int fill_order(const ed_node_t *n, int *order) {
    int t = n->kind == ED_TMPL ? tmpl_index(n->name) : -1, k = 0, i;

    if(t >= 0 && tmpls[t].call[0] >= 0) {
        for(i = 0; i < 4 && tmpls[t].call[i] >= 0; i++)
            order[k++] = tmpls[t].call[i];
        for(i = 0; i < n->slots; i++) { /* a box the call order leaves out comes last */
            int j;

            for(j = 0; j < k && order[j] != i; j++)
                ;
            if(j == k)
                order[k++] = i;
        }
        return k;
    }
    for(i = 0; i < n->slots; i++)
        order[k++] = i;
    return k;
}

bool ed_tab(editor_t *ed, int dir) {
    ed_node_t *n = ed->row->parent;
    int order[8], count, k, to;

    if(n == NULL)
        return false; /* not in a template */
    ed_deselect(ed, false);
    count = fill_order(n, order);
    for(k = 0; k < count && order[k] != ed->row->parent_slot; k++)
        ;
    to = k + (dir < 0 ? -1 : 1);
    if(to < 0) {
        before(ed, n);
    } else if(to >= count) {
        after(ed, n);
    } else {
        ed_row_t *row = n->slot[order[to]];
        int t = n->kind == ED_TMPL ? tmpl_index(n->name) : -1;

        ed->row = row;
        ed->pos = row->len;
        if(t >= 0 && tmpls[t].var_slot == order[to] && row->len > 0)
            ed->anchor = 0; /* the letter is selected, so typing another one replaces it and tabbing on keeps it */
    }
    return true;
}

char ed_typed_char(editor_t *ed, char c) {
    const ed_node_t *prev = ed->pos > 0 ? ed->row->items[ed->pos - 1] : NULL;

    /* - right after ^ or / is the negative sign */
    if(c != ED_SUB)
        return c;
    if(prev == NULL)
        return ED_NEG;
    if(prev->kind != ED_CHAR)
        return c;
    switch(prev->ch) {
    case '(': case ',': case '=': case '<': case '>': case ED_PLUS: case ED_SUB: case ED_TIMES: case ED_DIVIDE: case ED_NEG: case CH_LE: case CH_GE: case CH_NE: case CH_STO:
        return ED_NEG;
    default:
        return c;
    }
}

/* -- moving -- */

void ed_right(editor_t *ed) {
    ed_node_t *p;

    ed->anchor = -1;
    if(ed->pos < ed->row->len) {
        ed_node_t *n = ed->row->items[ed->pos];

        if(n->slots > 0)
            enter_first(ed, n);
        else
            ed->pos++;
        return;
    }

    /* stepping over a ghost ) makes it a real one, same as typing it */
    if(open_before(ed->row, ed->pos) && ed_insert_char(ed, ')'))
        return;

    /* at the end of a slot, next slot or out past the template */
    p = ed->row->parent;
    if(p == NULL)
        return;
    if(ed->row->parent_slot + 1 < p->slots) {
        ed->row = p->slot[ed->row->parent_slot + 1];
        ed->pos = 0;
    } else {
        after(ed, p);
    }
}

void ed_left(editor_t *ed) {
    ed_node_t *p;

    ed->anchor = -1;
    if(ed->pos > 0) {
        ed_node_t *n = ed->row->items[ed->pos - 1];

        if(n->slots > 0)
            enter_last(ed, n);
        else
            ed->pos--;
        return;
    }

    /* at the start of a slot, previous slot or out before the template */
    p = ed->row->parent;
    if(p == NULL)
        return;
    if(ed->row->parent_slot > 0) {
        ed->row = p->slot[ed->row->parent_slot - 1];
        ed->pos = ed->row->len;
    } else {
        before(ed, p);
    }
}

static int clamp(int pos, const ed_row_t *r) {
    return pos < r->len ? pos : r->len;
}

/* the slot over or under slot s of a template drawn stacked (the limits of an integral and a sum), -1 if there isn't one */
static int tmpl_vertical(const ed_node_t *p, int s, bool up) {
    if(strcmp(p->name, "integral") == 0) /* hi over lo, both at the body's side */
        return up ? (s == INT_LO || s == INT_BODY ? INT_HI : -1) : (s == INT_HI || s == INT_BODY ? INT_LO : -1);
    if(strcmp(p->name, "ncr") == 0)
        return up ? (s == NCR_R ? NCR_N : -1) : (s == NCR_N ? NCR_R : -1);
    if(strcmp(p->name, "sum") == 0 || strcmp(p->name, "product") == 0) /* hi over k = lo */
        return up ? (s == SUM_VAR || s == SUM_LO || s == SUM_BODY ? SUM_HI : -1) : (s == SUM_HI || s == SUM_BODY ? SUM_LO : -1);
    return -1;
}

bool ed_down(editor_t *ed) {
    ed_row_t *r;
    int t;

    ed->anchor = -1;
    for(r = ed->row; r->parent != NULL; r = r->parent->in) {
        ed_node_t *p = r->parent;

        /* top of a fraction -> bottom, root index -> radicand */
        if((p->kind == ED_FRAC || p->kind == ED_NROOT) && r->parent_slot == 0) {
            ed->pos = clamp(r == ed->row ? ed->pos : p->slot[1]->len, p->slot[1]);
            ed->row = p->slot[1];
            return true;
        }

        if(p->kind == ED_TMPL && (t = tmpl_vertical(p, r->parent_slot, false)) >= 0) {
            ed->pos = clamp(r == ed->row ? ed->pos : p->slot[t]->len, p->slot[t]);
            ed->row = p->slot[t];
            return true;
        }

        /* out of an exponent, back down to its base line */
        if(p->kind == ED_POW) {
            after(ed, p);
            return true;
        }
    }
    return false;
}

bool ed_up(editor_t *ed) {
    ed_row_t *r;
    int t;

    ed->anchor = -1;

    /* just after an exponent, back up into it */
    if(ed->pos > 0 && ed->row->items[ed->pos - 1]->kind == ED_POW) {
        enter_last(ed, ed->row->items[ed->pos - 1]);
        return true;
    }

    for(r = ed->row; r->parent != NULL; r = r->parent->in) {
        ed_node_t *p = r->parent;

        /* bottom of a fraction -> top, radicand -> root index */
        if((p->kind == ED_FRAC || p->kind == ED_NROOT) && r->parent_slot == 1) {
            ed->pos = clamp(r == ed->row ? ed->pos : p->slot[0]->len, p->slot[0]);
            ed->row = p->slot[0];
            return true;
        }
        if(p->kind == ED_TMPL && (t = tmpl_vertical(p, r->parent_slot, true)) >= 0) {
            ed->pos = clamp(r == ed->row ? ed->pos : p->slot[t]->len, p->slot[t]);
            ed->row = p->slot[t];
            return true;
        }
    }
    return false;
}

/* [2nd] + left/right, like the TI's own line editing */
void ed_home(editor_t *ed) {
    ed->anchor = -1;
    ed->row = ed->root;
    ed->pos = 0;
}

void ed_end(editor_t *ed) {
    ed->anchor = -1;
    ed->row = ed->root;
    ed->pos = ed->root->len;
}

/* --- selecting --- */

bool ed_has_selection(const editor_t *ed) {
    return ed->anchor >= 0 && ed->anchor != ed->pos;
}

/* at the edge of a slot the whole template it's in gets selected instead */
static void select_parent(editor_t *ed, bool leftwards) {
    ed_node_t *p = ed->row->parent;
    int at;

    if(p == NULL)
        return;
    at = index_of(p);
    ed->row = p->in;
    ed->pos = leftwards ? at : at + 1;
    ed->anchor = leftwards ? at + 1 : at;
}

/* cursor spot nearest (x, y) in row and the rows inside it. a row up or down counts 4x a step along */
static void nearest(const editor_t *ed, const layout_font_t *font, ed_row_t *row, int x, int y, ed_row_t **best_row, int *best_pos, long *best) {
    int p, i, j, cx, cy;

    for(p = 0; p <= row->len; p++) {
        editor_t probe = *ed;
        box_t *b;
        long d;

        probe.row = row;
        probe.pos = p;
        probe.anchor = -1;
        b = ed_layout(&probe, font, true);
        if(b == NULL || !layout_cursor(b, 0, 0, &cx, &cy)) {
            layout_free(b);
            continue;
        }
        layout_free(b);
        d = (long)(cx > x ? cx - x : x - cx) + 4L * (cy > y ? cy - y : y - cy);
        if(d < *best) {
            *best = d;
            *best_row = row;
            *best_pos = p;
        }
    }
    for(i = 0; i < row->len; i++)
        for(j = 0; j < row->items[i]->slots; j++)
            nearest(ed, font, row->items[i]->slot[j], x, y, best_row, best_pos, best);
}

void ed_click(editor_t *ed, const layout_font_t *font, int x, int y, bool extend) {
    ed_row_t *row = ed->row;
    int pos = ed->pos;
    long best = 1L << 30;

    nearest(ed, font, ed->root, x, y, &row, &pos, &best);
    if(extend && row == ed->row) {
        if(ed->anchor < 0)
            ed->anchor = ed->pos;
        ed->pos = pos;
        if(ed->anchor == ed->pos)
            ed->anchor = -1;
        return;
    }
    ed->row = row;
    ed->pos = pos;
    ed->anchor = -1;
}

void ed_select_all(editor_t *ed) {
    ed->anchor = 0;
    ed->pos = ed->row->len;
}

void ed_select_to(editor_t *ed, bool end) {
    if(ed->anchor < 0)
        ed->anchor = ed->pos;
    ed->pos = end ? ed->row->len : 0;
    if(ed->anchor == ed->pos)
        ed->anchor = -1;
}

void ed_select_left(editor_t *ed) {
    if(ed->anchor < 0)
        ed->anchor = ed->pos;
    if(ed->pos > 0)
        ed->pos--;
    else
        select_parent(ed, true);
    if(ed->anchor == ed->pos)
        ed->anchor = -1; /* nothing selected, a stale anchor made the next template's empty row look selected */
}

void ed_select_right(editor_t *ed) {
    if(ed->anchor < 0)
        ed->anchor = ed->pos;
    if(ed->pos < ed->row->len)
        ed->pos++;
    else
        select_parent(ed, false);
    if(ed->anchor == ed->pos)
        ed->anchor = -1;
}

void ed_deselect(editor_t *ed, bool to_start) {
    if(ed_has_selection(ed))
        ed->pos = to_start ? sel_start(ed) : sel_end(ed);
    ed->anchor = -1;
}

void ed_erase_selection(editor_t *ed) {
    int from, to;

    if(!ed_has_selection(ed)) {
        ed->anchor = -1;
        return;
    }
    from = sel_start(ed);
    to = sel_end(ed);
    while(to > from)
        node_free(row_remove(ed->row, --to));
    ed->pos = from;
    ed->anchor = -1;
}

/* copy paste */

void ed_row_free(ed_row_t *r) {
    row_free(r);
}

ed_row_t *ed_copy(const editor_t *ed) {
    if(!ed_has_selection(ed))
        return NULL;
    return row_copy(ed->row, sel_start(ed), sel_end(ed), NULL, 0, NULL, NULL);
}

ed_row_t *ed_row_copy(const ed_row_t *r) {
    return r != NULL ? row_copy(r, 0, r->len, NULL, 0, NULL, NULL) : NULL;
}

ed_row_t *ed_copy_line(const editor_t *ed) {
    if(ed->root->len == 0)
        return NULL;
    return row_copy(ed->root, 0, ed->root->len, NULL, 0, NULL, NULL);
}

bool ed_paste(editor_t *ed, const ed_row_t *clip) {
    int i;

    if(clip == NULL)
        return false;
    ed_erase_selection(ed);
    for(i = 0; i < clip->len; i++) {
        ed_node_t *n = node_copy(clip->items[i], NULL, NULL);

        if(n == NULL || !row_insert(ed->row, ed->pos, n)) {
            if(n != NULL)
                node_free(n);
            return false;
        }
        ed->pos++;
    }
    return true;
}

/*
    boxes back into editor rows, so an answer in the history can be pasted and
    picked apart. the boxes are what's on screen, already in display order, and
    nearly every kind is one of ours (frac, sup, root, parens, abs). the only
    guessing: a name before brackets is a function, and a minus with a space
    before it is a subtract
*/

static bool from_box(ed_row_t *r, const box_t *b);

static bool append(ed_row_t *r, ed_node_t *n) {
    if(n == NULL)
        return false;
    if(!row_insert(r, r->len, n)) {
        node_free(n);
        return false;
    }
    return true;
}

static bool from_children(ed_row_t *r, const box_t *k) {
    for(; k != NULL; k = k->next)
        if(!from_box(r, k))
            return false;
    return true;
}

static bool is_name(const box_t *b) {
    const char *s;

    if(b == NULL || b->kind != BOX_TEXT || b->text == NULL || b->text[0] == '\0' || b->text[1] == '\0')
        return false;
    for(s = b->text; *s != '\0'; s++)
        if(*s < 'a' || *s > 'z')
            return false;
    return true;
}

/* what comes before a function's brackets (sin, sin^-1, log_b, d/dx). NULL if k
   isn't one. the base of log_b goes in here too */
static ed_node_t *func_head(const box_t *k) {
    char name[8];

    if(is_name(k))
        return node_new(ED_FUNC, 0, k->text);

    if(k->kind == BOX_SUP && is_name(k->child) && strlen(k->child->text) < sizeof name - 1) {
        name[0] = 'a';
        strcpy(name + 1, k->child->text);
        return node_new(ED_FUNC, 0, name);
    }

    if(k->kind == BOX_SUB && is_name(k->child)) {
        ed_node_t *n = node_new(ED_LOGB, 0, NULL);

        if(n != NULL && !from_box(n->slot[0], k->child->next)) {
            node_free(n);
            return NULL;
        }
        return n;
    }

    if(k->kind == BOX_FRAC && k->child->kind == BOX_TEXT && strcmp(k->child->text, "d") == 0)
        return node_new(ED_FUNC, 0, "deriv");
    return NULL;
}

static bool from_text(ed_row_t *r, const char *s, bool after_space) {
    for(; *s != '\0'; s++) {
        char c = *s;

        if(c == CH_MINUS && !after_space)
            c = ED_NEG;
        else if(c == CH_CDOT)
            c = ED_TIMES;
        else if(c == CH_FUNC)
            c = 'f';   /* curly f is only a drawing */
        if(!append(r, node_new(ED_CHAR, c, NULL)))
            return false;
    }
    return true;
}

static bool row_reserve(ed_row_t *r, int extra);

static bool is_text(const box_t *b, const char *s) {
    return b != NULL && b->kind == BOX_TEXT && b->text != NULL && strcmp(b->text, s) == 0;
}

/*items of tmp cut at the first char at, before it to before and after it to after. false when it isn't there or no memory*/
static bool split_row(ed_row_t *tmp, char at, ed_row_t *before, ed_row_t *after) {
    int i, cut = -1;

    for(i = 0; i < tmp->len && cut < 0; i++)
        if(tmp->items[i]->kind == ED_CHAR && tmp->items[i]->ch == at)
            cut = i;
    if(cut < 0 || !row_reserve(before, cut) || !row_reserve(after, tmp->len - cut - 1))
        return false;
    for(i = 0; i < cut; i++)
        row_insert(before, before->len, row_remove(tmp, 0));
    node_free(row_remove(tmp, 0));
    while(tmp->len > 0)
        row_insert(after, after->len, row_remove(tmp, 0));
    return true;
}

/*lim with x->a under it and the bracket after it, as the limit template*/
static bool limit_from(ed_row_t *r, const box_t *lim, const box_t *arg) {
    ed_node_t *n = node_new(ED_TMPL, 0, "limit");
    ed_row_t *tmp = row_new(NULL, 0);
    bool ok = n != NULL && tmp != NULL && append(r, n) && from_box(tmp, lim->child->next);

    ok = ok && split_row(tmp, CH_ARROW, n->slot[LIM_VAR], n->slot[LIM_TO]) && from_children(n->slot[LIM_BODY], arg->child);
    row_free(tmp);
    return ok;
}

static bool from_box(ed_row_t *r, const box_t *b) {
    const box_t *k;
    ed_node_t *n;

    if(b == NULL)
        return true;

    switch(b->kind) {
    case BOX_ROW:
    case BOX_SELECT: {
        const box_t *prev = NULL;

        for(k = b->child; k != NULL; prev = k, k = k->next) {
            const box_t *arg = k->next;

            if(k->kind == BOX_SUB && is_text(k->child, "lim") && arg != NULL && arg->kind == BOX_PARENS) {
                if(!limit_from(r, k, arg))
                    return false;
                k = arg;
                continue;
            }

            /* a function and its brackets (or ln|x|, the bars are its brackets) */
            if(arg != NULL && (arg->kind == BOX_PARENS || arg->kind == BOX_ABS) &&
               (n = func_head(k)) != NULL) {
                ed_row_t *slot = n->slot[n->kind == ED_LOGB ? 1 : 0];

                if(!append(r, n))
                    return false;
                if(!(arg->kind == BOX_PARENS ? from_children(slot, arg->child) : from_box(slot, arg)))
                    return false;
                k = arg;
                continue;
            }

            if(k->kind == BOX_TEXT) {
                if(!from_text(r, k->text, prev != NULL && prev->kind == BOX_SPACE))
                    return false;
            } else if(!from_box(r, k)) {
                return false;
            }
        }
        return true;
    }

    case BOX_TEXT:
        return from_text(r, b->text, false);

    case BOX_FRAC:
        n = node_new(ED_FRAC, 0, NULL);
        return append(r, n) && from_box(n->slot[0], b->child) && from_box(n->slot[1], b->child->next);

    case BOX_SUP:
        /* the base is just whatever's before the exponent */
        if(!from_box(r, b->child))
            return false;
        n = node_new(ED_POW, 0, NULL);
        return append(r, n) && from_box(n->slot[0], b->child->next);

    case BOX_ROOT:
        if(b->child->next == NULL) {
            n = node_new(ED_SQRT, 0, NULL);
            return append(r, n) && from_box(n->slot[0], b->child);
        }
        n = node_new(ED_NROOT, 0, NULL);
        return append(r, n) && from_box(n->slot[0], b->child->next) && from_box(n->slot[1], b->child);

    case BOX_PARENS:
    case BOX_ABS:
        n = node_new(b->kind == BOX_PARENS ? ED_PARENS : ED_ABS, 0, NULL);
        return append(r, n) && from_children(n->slot[0], b->child);

    case BOX_SUB:
        return from_children(r, b->child);

    case BOX_INTEGRAL: {
        const box_t *body = b->child, *last = NULL;
        char sign[2] = { CH_INTEGRAL, '\0' };

        for(k = body != NULL && body->kind == BOX_ROW ? body->child : NULL; k != NULL; k = k->next)
            last = k->next == NULL ? k : last;
        if(last != NULL && last->kind == BOX_ROW && is_text(last->child, "d") && last->child->next != NULL) {
            /* f, a space and d with the letter: the integral template, limits when it has them */
            n = node_new(ED_TMPL, 0, "integral");
            if(!append(r, n) || !from_box(n->slot[INT_VAR], last->child->next))
                return false;
            for(k = body->child; k != NULL && k != last; k = k->next)
                if(k->kind != BOX_SPACE && !from_box(n->slot[INT_BODY], k))
                    return false;
            if(b->child->next != NULL && b->child->next->next != NULL)
                return from_box(n->slot[INT_HI], b->child->next) && from_box(n->slot[INT_LO], b->child->next->next);
            return true;
        }
        /* the sign, the limits, then the body, the order they were typed in */
        return from_text(r, sign, false) && from_children(r, b->child->next) && from_box(r, b->child);
    }

    case BOX_SUM: { /* the body, the top, then k = from underneath */
        ed_row_t *tmp = row_new(NULL, 0);
        bool ok;

        n = node_new(ED_TMPL, 0, b->style ? "product" : "sum");
        ok = tmp != NULL && append(r, n) && from_box(n->slot[SUM_BODY], b->child) && from_box(n->slot[SUM_HI], b->child->next)
             && from_box(tmp, b->child->next->next) && split_row(tmp, '=', n->slot[SUM_VAR], n->slot[SUM_LO]);
        row_free(tmp);
        return ok;
    }

    default:
        return true;    /* spaces, cursor, empty slots */
    }
}

bool ed_load(editor_t *ed, const ed_row_t *row, bool at_end) {
    ed_row_t *copy = row_copy(row, 0, row->len, NULL, 0, NULL, NULL);

    if(copy == NULL)
        return false;
    ed_free(ed);
    ed_init(ed);
    row_free(ed->root);
    ed->root = ed->row = copy;
    ed->pos = at_end ? copy->len : 0;
    return true;
}

ed_row_t *ed_from_box(const box_t *b) {
    ed_row_t *r = row_new(NULL, 0);

    if(r != NULL && !from_box(r, b)) {
        row_free(r);
        return NULL;
    }
    return r;
}

ed_row_t *ed_from_tree(pcas_ast_t *e) {
    box_t *b = layout_build(e, &draw_font);
    ed_row_t *row;

    if(b == NULL)
        return NULL;
    layout_finish(b, &draw_font);
    row = ed_from_box(b);
    layout_free(b);
    return row;
}

/* undo */

/* the line as it is now onto a stack of steps, the oldest dropped when it's full */
static void push_state(editor_t *ed, ed_state_t *stack, int *len) {
    ed_state_t s;

    s.row = NULL;
    s.root = row_copy(ed->root, 0, ed->root->len, NULL, 0, ed->row, &s.row);
    s.pos = ed->pos;
    if(s.root == NULL)
        return;     /* no memory, that step just can't be undone */
    if(*len == ED_UNDO_MAX) {
        row_free(stack[0].root);
        memmove(&stack[0], &stack[1], (ED_UNDO_MAX - 1) * sizeof(ed_state_t));
        (*len)--;
    }
    stack[(*len)++] = s;
}

void ed_checkpoint(editor_t *ed) {
#ifdef ED_REDO
    while(ed->redo_len > 0) /* a new edit ends what could be redone */
        row_free(ed->redo[--ed->redo_len].root);
#endif
    push_state(ed, ed->undo, &ed->undo_len);
}

bool ed_undo(editor_t *ed) {
    ed_state_t *s;

    if(ed->undo_len == 0)
        return false;
#ifdef ED_REDO
    push_state(ed, ed->redo, &ed->redo_len);
#endif
    s = &ed->undo[--ed->undo_len];
    row_free(ed->root);
    ed->root = s->root;
    ed->row = s->row;
    ed->pos = s->pos;
    ed->anchor = -1;
    return true;
}

#ifdef ED_REDO
bool ed_redo(editor_t *ed) {
    ed_state_t *s;

    if(ed->redo_len == 0)
        return false;
    push_state(ed, ed->undo, &ed->undo_len);
    s = &ed->redo[--ed->redo_len];
    row_free(ed->root);
    ed->root = s->root;
    ed->row = s->row;
    ed->pos = s->pos;
    ed->anchor = -1;
    return true;
}
#endif

/* deleting (the fiddly bit) */

/* room for extra more items, so moving nodes in can't fail halfway (a node that's
   been taken out and can't go back in would just be lost) */
static bool row_reserve(ed_row_t *r, int extra) {
    ed_node_t **items;

    if(r->len + extra <= r->cap)
        return true;
    items = realloc(r->items, (r->len + extra) * sizeof(ed_node_t *));
    if(items == NULL)
        return false;
    r->items = items;
    r->cap = r->len + extra;
    return true;
}

/* moves everything in from into to at pos, returns how many */
static int move_items(ed_row_t *from, ed_row_t *to, int pos) {
    int n = 0;

    while(from->len > 0)
        row_insert(to, pos + n++, row_remove(from, 0));
    return n;
}

/* half of a fraction going inline: x+1 needs brackets to stay the top, x doesn't */
static int move_part(ed_row_t *from, ed_row_t *to, int pos) {
    ed_node_t *parens;

    if(from->len > 1 && (parens = node_new(ED_PARENS, 0, NULL)) != NULL) {
        if(row_reserve(parens->slot[0], from->len)) {
            move_items(from, parens->slot[0], 0);
            row_insert(to, pos, parens);
            return 1;
        }
        node_free(parens);
    }
    return move_items(from, to, pos);
}

/*
    takes template n out and leaves what was in it, cursor where n started.
    sin(x+1) -> x+1, (a)/(b) -> a/b, x^(2) -> x2. roots and log_b keep the main
    part, the index / base goes (theres nowhere sensible to put it ugh)
*/
static void unwrap(editor_t *ed, ed_node_t *n) {
    ed_row_t *in = n->in, *main = n->slot[main_index(n)];
    int total = 1, k;
    int at = index_of(n), pos = at;
    ed_node_t *bar = NULL;

    if(n->kind == ED_FRAC && n->slot[1]->len > 0)
        bar = node_new(ED_CHAR, ED_DIVIDE, NULL);
    for(k = 0; k < n->slots; k++)
        total += n->slot[k]->len;
    if(!row_reserve(in, total)) {
        if(bar != NULL)
            node_free(bar);
        return;     /* out of memory, leave it be */
    }

    row_remove(in, at);
    if(n->kind == ED_FRAC) {
        pos += move_part(n->slot[0], in, pos);
        if(bar != NULL) {
            row_insert(in, pos++, bar);
            pos += move_part(n->slot[1], in, pos);
        }
    } else {
        move_items(main, in, pos);
    }
    node_free(n);

    ed->row = in;
    ed->pos = at;
    ed->anchor = -1;
}

void ed_backspace(editor_t *ed) {
    ed_node_t *p;

    if(ed_has_selection(ed)) {
        ed_erase_selection(ed);
        return;
    }
    ed->anchor = -1;
    if(ed->pos > 0) {
        ed_node_t *n = ed->row->items[ed->pos - 1];

        if(n->slots > 0) {
            enter_last(ed, n);  /* walk into it */
        } else {
            node_free(row_remove(ed->row, ed->pos - 1));
            ed->pos--;
        }
        return;
    }

    p = ed->row->parent;
    if(p == NULL)
        return;

    if(all_empty(p)) {
        ed_row_t *in = p->in;
        int at = index_of(p);

        node_free(row_remove(in, at));
        ed->row = in;
        ed->pos = at;
    } else if(ed->row->parent_slot > 0) {
        ed->row = p->slot[ed->row->parent_slot - 1];
        ed->pos = ed->row->len;
    } else {
        unwrap(ed, p);  /* start of sin(x+1), so the sin( goes and x+1 stays */
    }
}

void ed_delete(editor_t *ed) {
    if(ed_has_selection(ed)) {
        ed_erase_selection(ed);
        return;
    }
    ed->anchor = -1;
    if(ed->pos >= ed->row->len)
        return;
    if(ed->row->items[ed->pos]->slots > 0 && !all_empty(ed->row->items[ed->pos]))
        unwrap(ed, ed->row->items[ed->pos]);
    else
        node_free(row_remove(ed->row, ed->pos));
}

/* names, see editor.h */

bool (*ed_name_lookup)(const char *letters, int n, ed_name_t *out) = NULL;
const ed_row_t *(*ed_ans)(void) = NULL;
const char *ed_error = NULL;
static char error_buf[64];

/* reading ans's own row, where "ans" is just letters again. an answer of a*n*s
   is drawn "ans", and reading that as ans would go round forever */
static bool in_ans;

static const ed_row_t *ans_row(void) {
    return ed_ans != NULL && !in_ans ? ed_ans() : NULL;
}

static bool is_letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* the letters starting at item i, lowercased into buf. 0 if items[i] isn't one */
static int letter_run(const ed_row_t *r, int i, char *buf, int max) {
    int n = 0;

    while(i + n < r->len && n < max && r->items[i + n]->kind == ED_CHAR && is_letter(r->items[i + n]->ch)) {
        buf[n] = (char)(r->items[i + n]->ch | 0x20);
        n++;
    }
    return n;
}

/* the name at letters[k] of a run of n letters. with nothing plugged in, or no match, it's one
   plain letter (len 1 and the rest zero) */
static void next_name(const char *letters, int k, int n, ed_name_t *nm) {
    const ed_row_t *ans = ans_row();

    /* ans is the last answer, a stored value like any other except it moves */
    if(ans != NULL && n - k >= 3 && memcmp(letters + k, "ans", 3) == 0) {
        memset(nm, 0, sizeof *nm);
        nm->len = 3;
        nm->row = ans;
        nm->bold = true;
        return;
    }
    if(ed_name_lookup == NULL || !ed_name_lookup(letters + k, n - k, nm) || nm->len <= 0
       /* e and i are the constants on their own, in a run of letters they're plain letters (x*i*y for the constant) */
       || (n > 1 && nm->len == 1 && nm->engine != NULL && (nm->engine[0] == 'e' || nm->engine[0] == 'i') && nm->engine[1] == '\0')) {
        memset(nm, 0, sizeof *nm);
        nm->len = 1;
    }
}

/* turning the tree into an engine string */

typedef struct {
    char *s;
    int len, cap;
    bool bad;       /* empty slot, exponent with no base, out of memory */
} out_t;

#define OUT_MAX 8192 /* chars of engine text. functions that use their parameter a lot, inside each other, grow like 8^6 */

static void put(out_t *o, const char *text) {
    int n = (int)strlen(text);

    if(o->bad)
        return;
    if(o->len + n >= OUT_MAX) {
        ed_error = "too long";
        o->bad = true;
        return;
    }
    if(o->len + n + 1 > o->cap) {
        int cap = (o->len + n + 1) * 2;
        char *s = realloc(o->s, cap);

        if(s == NULL) {
            o->bad = true;
            return;
        }
        o->s = s;
        o->cap = cap;
    }
    memcpy(o->s + o->len, text, n + 1);
    o->len += n;
}

static void put_row(out_t *o, const ed_row_t *r);

static void put_char(out_t *o, char c) {
    char s[2];

    switch(c) {
    case ED_SUB:    put(o, "_");     return;
    case ED_NEG:    put(o, "-");     return;
    case CH_PI:     put(o, "pi");    return;
    case CH_THETA:  put(o, "theta"); return;
    case CH_EULER:  put(o, "e");     return;
    case CH_IMAG:   put(o, "i");     return;
    case CH_INF:    put(o, "inf");   return;
    case ED_SCI:    put(o, "[E]");   return;
    case CH_STO:    /* the app catches store lines before this, so it's in the wrong place */
        ed_error = "store: value -> name";
        o->bad = true;
        return;
    default:
        break;
    }

    /* variables are capitals for the engine */
    s[0] = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
    s[1] = '\0';
    put(o, s);
}

/* while a stored function's body goes out: its parameter letter and the argument text that stands for it. 0 outside, and inside a stored value's own row */
static char fn_param;
static const char *fn_arg;

/* a bound variable (integral(,x), d/dx) can't also be the parameter. var NULL is the x of d/dx */
static bool bound_var(out_t *o, const ed_row_t *var) {
    char c = 'x';

    if(fn_param == 0)
        return false;
    if(var != NULL) {
        if(var->len != 1 || var->items[0]->kind != ED_CHAR || !is_letter(var->items[0]->ch))
            return false;
        c = (char)(var->items[0]->ch | 0x20);
    }
    if(c != fn_param)
        return false;
    error_buf[0] = c;
    strcpy(error_buf + 1, ": bound");
    ed_error = error_buf;
    o->bad = true;
    return true;
}

/* integral(f,x,a,b), integral(f,x) with no limits, limit(f,x,a), deriv(f,x,a). the sum and the product are commands, they only go out as one (see ed_command_arg) */
static void put_tmpl(out_t *o, const ed_node_t *n) {
    if(strcmp(n->name, "integral") == 0) {
        bool none = n->slot[INT_LO]->len == 0 && n->slot[INT_HI]->len == 0;

        if(bound_var(o, n->slot[INT_VAR]))
            return;
        put(o, "integral("); put_row(o, n->slot[INT_BODY]); put(o, ","); put_row(o, n->slot[INT_VAR]);
        if(!none) {
            put(o, ","); put_row(o, n->slot[INT_LO]); put(o, ","); put_row(o, n->slot[INT_HI]);
        }
        put(o, ")");
    } else if(strcmp(n->name, "limit") == 0) {
        if(bound_var(o, n->slot[LIM_VAR]))
            return;
        put(o, "limit("); put_row(o, n->slot[LIM_BODY]); put(o, ","); put_row(o, n->slot[LIM_VAR]); put(o, ","); put_row(o, n->slot[LIM_TO]); put(o, ")");
    } else if(strcmp(n->name, "ncr") == 0) {
        put(o, "ncr("); put_row(o, n->slot[NCR_N]); put(o, ","); put_row(o, n->slot[NCR_R]); put(o, ")");
    } else if(strcmp(n->name, "derivat") == 0) {
        if(bound_var(o, NULL))
            return;
        put(o, "deriv("); put_row(o, n->slot[DER_BODY]); put(o, ",X,"); put_row(o, n->slot[DER_AT]); put(o, ")");
    } else {
        ed_error = "sum or product: own line";
        o->bad = true;
    }
}

static void put_node(out_t *o, const ed_node_t *n, bool first) {
    switch(n->kind) {
    case ED_CHAR:
        put_char(o, n->ch);
        break;
    case ED_FRAC:
        put(o, "(("); put_row(o, n->slot[0]); put(o, ")/("); put_row(o, n->slot[1]); put(o, "))");
        break;
    case ED_POW:
        if(first)
            o->bad = true;          /* nothing to raise */
        put(o, "^("); put_row(o, n->slot[0]); put(o, ")");
        break;
    case ED_SQRT:
        put(o, "sqrt("); put_row(o, n->slot[0]); put(o, ")");
        break;
    case ED_NROOT:
        put(o, "(("); put_row(o, n->slot[0]); put(o, ")root("); put_row(o, n->slot[1]); put(o, "))");
        break;
    case ED_PARENS:
        put(o, "("); put_row(o, n->slot[0]); put(o, ")");
        break;
    case ED_ABS:
        put(o, "abs("); put_row(o, n->slot[0]); put(o, ")");
        break;
    case ED_FUNC:
        if(strcmp(n->name, "deriv") == 0) {
            /* d/dx, with respect to x, evaluated at x */
            if(bound_var(o, NULL))
                return;
            put(o, "deriv("); put_row(o, n->slot[0]); put(o, ",X,X)");
        } else {
            put(o, n->name); put(o, "("); put_row(o, n->slot[0]); put(o, ")");
        }
        break;
    case ED_LOGB:
        put(o, "logb("); put_row(o, n->slot[1]); put(o, ","); put_row(o, n->slot[0]); put(o, ")");
        break;
    case ED_TMPL:
        put_tmpl(o, n);
        break;
    }
}

/* a stored equation only makes sense as solve's or system's argument, put_row says no elsewhere */
static bool allow_equations;

static bool row_has_equals(const ed_row_t *r) {
    int i;

    for(i = 0; i < r->len; i++)
        if(r->items[i]->kind == ED_CHAR && r->items[i]->ch == '=')
            return true;
    return false;
}

/* the ) that shuts the ( at items[at], the row's end when it's a ghost */
static int group_close(const ed_row_t *r, int at) {
    int depth = 0, j;

    for(j = at; j < r->len; j++) {
        if(r->items[j]->kind != ED_CHAR)
            continue;
        if(r->items[j]->ch == '(')
            depth++;
        else if(r->items[j]->ch == ')' && --depth == 0)
            return j;
    }
    return r->len;
}

/* items [from, to) of r as engine text */
static void put_slice(out_t *o, const ed_row_t *r, int from, int to) {
    ed_row_t *slice = ed_row_slice(r, from, to);

    if(slice == NULL) {
        o->bad = true;
        return;
    }
    put_row(o, slice);
    row_free(slice);
}

#define FN_DEPTH_MAX 6 /* functions inside functions, a loop (f in g in f) stops here */
static int fn_depth;

/* the stored function nm called with items [from, to) of r: its body with the parameter written as (those items) */
static void put_call(out_t *o, ed_name_t nm, const ed_row_t *r, int from, int to) {
    out_t arg = { NULL, 0, 0, false };
    ed_row_t *slice = ed_row_slice(r, from, to);
    char was_param = fn_param;
    const char *was_arg = fn_arg;

    if(slice == NULL) {
        o->bad = true;
        return;
    }
    put_row(&arg, slice); /* read where the call is, so a parameter of the function around it is filled in */
    row_free(slice);
    if(arg.bad || arg.s == NULL) {
        o->bad = true;
    } else {
        fn_param = nm.param;
        fn_arg = arg.s;
        fn_depth++;
        put(o, "(");
        put_row(o, nm.row);
        put(o, ")");
        fn_depth--;
        fn_param = was_param;
        fn_arg = was_arg;
    }
    free(arg.s);
}

static void put_row(out_t *o, const ed_row_t *r) {
    int i, open = 0;

    if(r->len == 0)
        o->bad = true;
    for(i = 0; i < r->len; ) {
        char letters[32];
        int n = letter_run(r, i, letters, (int)sizeof letters), k;
        ed_name_t nm;

        if(n == 0) {
            const ed_node_t *c = r->items[i];

            if(c->kind == ED_CHAR && c->ch == '(') {
                /* nothing in it yet, same as an empty slot */
                if(i + 1 == r->len || (r->items[i + 1]->kind == ED_CHAR && r->items[i + 1]->ch == ')'))
                    o->bad = true;
                open++;
            } else if(c->kind == ED_CHAR && c->ch == ')' && open > 0)
                open--;
            put_node(o, c, i == 0);
            i++;
            continue;
        }

        /* a run of letters goes out as its names, longest from the left (editor.h) */
        for(k = 0; k < n; k += nm.len) {
            if(fn_param != 0 && letters[k] == fn_param) {
                /* the paramater of the function being read, before any name that starts with it */
                put(o, "(");
                put(o, fn_arg);
                put(o, ")");
                nm.len = 1;
                continue;
            }
            next_name(letters, k, n, &nm);
            if(nm.row != NULL && nm.param != 0) {
                /* a stored function: f(arg) is its body with the parameter written as (arg) */
                int at = i + k + nm.len, close = -1, depth = 0, j;
                bool called = k + nm.len == n && at < r->len && r->items[at]->kind == ED_CHAR && r->items[at]->ch == '(';

                for(j = at; called && j < r->len; j++) {
                    if(r->items[j]->kind != ED_CHAR)
                        continue;
                    if(r->items[j]->ch == '(')
                        depth++;
                    else if(r->items[j]->ch == ')' && --depth == 0) {
                        close = j;
                        break;
                    }
                }
                if(called && close < 0)
                    close = r->len; /* a ghost bracket shuts at the end of the row, like everywhere else */
                if(!called || fn_depth >= FN_DEPTH_MAX) {
                    memcpy(error_buf, letters + k, (size_t)nm.len);
                    strcpy(error_buf + nm.len, called ? ": loop" : ": function");
                    ed_error = error_buf;
                    o->bad = true;
                    return;
                }
                put_call(o, nm, r, at + 1, close);
                if(o->bad)
                    return;
                i = close + 1;
                n = 0;
                break;
            }
            if(nm.row == NULL && nm.len == 1 && (letters[k] == 'f' || letters[k] == 'g' || letters[k] == 'h') && k + 1 == n
               && i + n < r->len && r->items[i + n]->kind == ED_CHAR && r->items[i + n]->ch == '(') {
                /* an unknown function called, apply(F,arg) */
                int close = group_close(r, i + n);

                put(o, "apply(");
                put_char(o, r->items[i + k]->ch);
                put(o, ",");
                put_slice(o, r, i + n + 1, close);
                put(o, ")");
                if(o->bad)
                    return;
                i = close + 1;
                n = 0;
                break;
            }
            if(nm.row != NULL) {
                /* a stored value in its place. read the same way, so it's live */
                bool was = in_ans;
                char was_param = fn_param;

                fn_param = 0; /* a letter in there is its own, not the parameter */
                if(row_has_equals(nm.row)) {
                    if(!allow_equations) {
                        memcpy(error_buf, letters + k, (size_t)nm.len);
                        strcpy(error_buf + nm.len, ": equation");
                        ed_error = error_buf;
                        o->bad = true;
                        fn_param = was_param;
                        return;
                    }
                    in_ans = in_ans || nm.row == ans_row();
                    put_row(o, nm.row);
                } else {
                    in_ans = in_ans || nm.row == ans_row();
                    put(o, "(");
                    put_row(o, nm.row);
                    put(o, ")");
                }
                in_ans = was;
                fn_param = was_param;
            } else if(nm.engine != NULL) {
                put(o, nm.engine);
            } else {
                put_char(o, r->items[i + k]->ch);
            }
        }
        i += n;
    }

    /* the ghost brackets: a ( nobody closed shuts at the end of its row, right
       where it's drawn, so 2(x+1 is 2(x+1) */
    while(open-- > 0)
        put(o, ")");
}

/* the end of the bracket group that opens at s[i], -1 when it doesn't close */
static int group_end(const char *s, int i) {
    int depth = 0;

    for(; s[i] != '\0'; i++) {
        if(s[i] == '(')
            depth++;
        else if(s[i] == ')' && --depth == 0)
            return i;
    }
    return -1;
}

/* sin^4(x) is how a textbook writes sin(x)^4, the editor gives sin^(4)(X). written as (sin(X))^(4) for the parser.
   sin^-1(x) is asin(x). takes s and gives back the new text (or s when nothing needed it). arguments are copied as they are, fn_powers goes again for the ones inside */
static char *fn_powers_once(char *s) {
    static const char *const names[] = { "sinh", "cosh", "tanh", "sin", "cos", "tan", "cot", "sec", "csc", "ln", "log" };
    char *out;
    int i, o = 0, n, k, e, a, len;
    bool any = false;

    if(s == NULL)
        return NULL;
    len = (int)strlen(s);
    out = malloc(2 * (size_t)len + 1);
    if(out == NULL)
        return s;
    for(i = 0; i < len; ) {
        for(k = 0; k < (int)(sizeof names / sizeof names[0]); k++) {
            n = (int)strlen(names[k]);
            if(strncmp(s + i, names[k], (size_t)n) != 0 || (i > 0 && s[i - 1] >= 'a' && s[i - 1] <= 'z') || s[i + n] != '^' || s[i + n + 1] != '(')
                continue;
            e = group_end(s, i + n + 1);
            if(e < 0 || s[e + 1] != '(')
                continue;
            a = group_end(s, e + 1);
            if(a < 0)
                continue;
            if(e - (i + n + 2) == 2 && (s[i + n + 2] == '_' || s[i + n + 2] == '-') && s[i + n + 3] == '1') { /* sin^-1(x) is asin(x) */
                if(k >= 9) /* not ln, log */
                    continue;
                out[o++] = 'a';
                memcpy(out + o, names[k], (size_t)n);
                o += n;
                memcpy(out + o, s + e + 1, (size_t)(a - e));
                o += a - e;
                i = a + 1;
                any = true;
                break;
            }
            out[o++] = '(';
            memcpy(out + o, names[k], (size_t)n);
            o += n;
            memcpy(out + o, s + e + 1, (size_t)(a - e)); /* (arg) */
            o += a - e;
            out[o++] = ')';
            out[o++] = '^';
            memcpy(out + o, s + i + n + 1, (size_t)(e - (i + n))); /* (exponent) */
            o += e - (i + n);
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

static char *fn_powers(char *s) {
    char *t;

    while((t = fn_powers_once(s)) != s)
        s = t;
    return s;
}

char *ed_to_engine(const editor_t *ed) {
    out_t o = { NULL, 0, 0, false };

    ed_error = NULL;
    put_row(&o, ed->root);
    if(o.bad) {
        free(o.s);
        return NULL;
    }
    return fn_powers(o.s);
}

char *ed_row_to_engine(const ed_row_t *r) {
    out_t o = { NULL, 0, 0, false };

    ed_error = NULL;
    put_row(&o, r);
    if(o.bad) {
        free(o.s);
        return NULL;
    }
    return fn_powers(o.s);
}

static const char *const commands[] = { "expand", "factor", "eval", "solve", "asym", "domain", IF_RANGE("range",) "system",
                                        IF_SLOPE("slope",) IF_DIST("dist",) IF_MID("mid",) IF_PAR("par",) IF_PERP("perp",) "roots", IF_FROMROOTS("fromroots",) IF_INVERSE("inverse",) IF_DISCRIMINANT("discriminant",) IF_PARABOLA("parabola",)
                                        IF_TRIANGLE("triangle",) IF_AMPLITUDE("amplitude",) IF_PAND("pand",) IF_POR("por",)
                                        IF_ELLIPSE("ellipse",) IF_HYPERBOLA("hyperbola",) IF_PIECEWISE("piecewise",)
                                        IF_CIRCLE("circle",) IF_RECT("rect",) IF_SQUARE("square",) IF_TRAP("trap",) IF_SPHERE("sphere",) IF_CYL("cyl",) IF_CONE("cone",) IF_CUBE("cube",)
                                        IF_BOX("box",) IF_POLYGON("polygon",)
                                        IF_TANGENT("tangent",) IF_NORMAL("normal",) IF_CRITICAL("critical",) IF_EXTREMA("extrema",) IF_INFLECT("inflect",) IF_IMPLICIT("implicit",) IF_INCREASING("increasing",) IF_TAYLOR("taylor",) IF_APART("apart",) IF_DIVIDE("divide",) IF_SUM("sum",) IF_PRODUCT("product",) IF_RADIUS("radius",)
                                        IF_AVERAGE("average",) IF_AREA("area",) IF_MVT("mvt",) IF_CONTINUOUS("continuous",) IF_VOLUME("volume",) IF_ABSOLUTE("absolute",) IF_INITIAL("initial",) IF_RIEMANN("riemann",) IF_LINEAR("linear",) IF_NEWTON("newton",) IF_DEFINITION("definition",) IF_DELTA("delta",) IF_ARCLENGTH("arclength",) IF_SURFACE("surface",) IF_TOINT("toint",) IF_TOSUM("tosum",) IF_SUBST("subst",) IF_GIVEN("given",) };

const char *ed_command(const editor_t *ed) {
    const ed_node_t *n;
    unsigned i;

    if(ed->root->len != 1 || (ed->root->items[0]->kind != ED_FUNC && ed->root->items[0]->kind != ED_TMPL))
        return NULL;

    n = ed->root->items[0];
    for(i = 0; i < sizeof commands / sizeof commands[0]; i++)
        if(strcmp(n->name, commands[i]) == 0)
            return commands[i];
    return NULL;
}

bool ed_is_command(const char *name) {
    unsigned i;

    for(i = 0; i < sizeof commands / sizeof commands[0]; i++)
        if(strcmp(name, commands[i]) == 0)
            return true;
    return false;
}

bool ed_has_command(const char *s) {
    const char *p;
    unsigned i;

    for(i = 0; i < sizeof commands / sizeof commands[0]; i++)
        for(p = strstr(s, commands[i]); p != NULL; p = strstr(p + 1, commands[i]))
            if(p[strlen(commands[i])] == '(')
                return true;
    return false;
}

/*deepest command first, so the one found has none inside it. the line itself doesn't count when it is one command*/
static bool inner_in(ed_row_t *r, bool is_root, ed_row_t **row, int *idx) {
    int i, k;

    for(i = 0; i < r->len; i++) {
        ed_node_t *n = r->items[i];

        for(k = 0; k < n->slots; k++)
            if(inner_in(n->slot[k], false, row, idx))
                return true;
        if((n->kind == ED_FUNC || n->kind == ED_TMPL) && ed_is_command(n->name) && !(is_root && r->len == 1)) {
            *row = r;
            *idx = i;
            return true;
        }
    }
    return false;
}

bool ed_inner_command(const editor_t *ed, ed_row_t **row, int *idx) {
    return inner_in(ed->root, true, row, idx);
}

ed_row_t *ed_item_row(const ed_row_t *row, int idx) {
    return row_copy(row, idx, idx + 1, NULL, 0, NULL, NULL);
}

bool ed_item_replace(ed_row_t *row, int idx, const ed_row_t *with) {
    ed_node_t *p = node_new(ED_PARENS, 0, NULL);
    int i;

    if(p == NULL)
        return false;
    for(i = 0; i < with->len; i++) {
        ed_node_t *c = node_copy(with->items[i], NULL, NULL);

        if(c == NULL || !row_insert(p->slot[0], i, c)) {
            if(c != NULL)
                node_free(c);
            node_free(p);
            return false;
        }
    }
    node_free(row_remove(row, idx));
    return row_insert(row, idx, p);
}

bool ed_command_empty(const editor_t *ed) {
    return ed_command(ed) != NULL && ed->root->items[0]->slot[0]->len == 0;
}

char *ed_command_arg(const editor_t *ed) {
    out_t o = { NULL, 0, 0, false };
    const char *cmd = ed_command(ed);

    if(cmd == NULL)
        return NULL;

    ed_error = NULL;
    allow_equations = strcmp(cmd, "solve") == 0 || strcmp(cmd, "system") == 0;
    if(ed->root->items[0]->kind == ED_TMPL) {
        /* the sum or product template, f,k,from,to */
        const ed_node_t *t = ed->root->items[0];

        put_row(&o, t->slot[SUM_BODY]); put(&o, ","); put_row(&o, t->slot[SUM_VAR]); put(&o, ","); put_row(&o, t->slot[SUM_LO]); put(&o, ","); put_row(&o, t->slot[SUM_HI]);
    } else {
        put_row(&o, ed->root->items[0]->slot[0]);
    }
    allow_equations = false;
    if(o.bad) {
        free(o.s);
        return NULL;
    }
    return fn_powers(o.s);
}

/* copies items [from, to) of src onto the end of dst, with ans swapped for the
   answer itself in brackets. a stored value gets read live, so an ans left in it
   would follow every new answer around (and ans -> a with a in the answer loops) */
static bool freeze(ed_row_t *dst, const ed_row_t *src, int from, int to) {
    int i, k, s;

    for(i = from; i < to; ) {
        char letters[32];
        int n = letter_run(src, i, letters, (int)sizeof letters);
        ed_name_t nm;

        if(n == 0) {
            const ed_node_t *c = src->items[i++];
            ed_node_t *copy = node_new(c->kind, c->ch, c->name);

            if(!append(dst, copy))
                return false;
            for(s = 0; s < copy->slots; s++)
                if(!freeze(copy->slot[s], c->slot[s], 0, c->slot[s]->len))
                    return false;
            continue;
        }

        for(k = 0; k < n; k += nm.len) {
            next_name(letters, k, n, &nm);
            if(nm.row != NULL && nm.row == ans_row()) {
                ed_node_t *parens = node_new(ED_PARENS, 0, NULL);
                int j;

                if(!append(dst, parens))
                    return false;
                for(j = 0; j < nm.row->len; j++)
                    if(!append(parens->slot[0], node_copy(nm.row->items[j], NULL, NULL)))
                        return false;
            } else {
                int j;

                for(j = 0; j < nm.len; j++)
                    if(!append(dst, node_copy(src->items[i + k + j], NULL, NULL)))
                        return false;
            }
        }
        i += n;
    }
    return true;
}

ed_row_t *ed_row_slice(const ed_row_t *r, int from, int to) {
    ed_row_t *out = row_new(NULL, 0);

    if(out != NULL && !freeze(out, r, from, to)) {
        row_free(out);
        return NULL;
    }
    return out;
}

int ed_row_find_char(const ed_row_t *r, char c) {
    int i;

    for(i = 0; i < r->len; i++)
        if(r->items[i]->kind == ED_CHAR && r->items[i]->ch == c)
            return i;
    return -1;
}

int ed_row_find_last(const ed_row_t *r, char c) {
    int i;

    for(i = r->len - 1; i >= 0; i--)
        if(r->items[i]->kind == ED_CHAR && r->items[i]->ch == c)
            return i;
    return -1;
}

const ed_row_t *ed_command_row(const editor_t *ed) {
    return ed_command(ed) != NULL ? ed->root->items[0]->slot[0] : NULL;
}

/* integral( limit( sum( product( typed with plain commas become the template, so the history shows the sign. a relation in an argument (0<=x<=3) leaves it typed */
static bool fold_call(editor_t *ed, const char *word, int w) {
    ed_row_t *r = ed->root, *args[4];
    int i, depth = 0, start = w + 1, n = 0, end, t = tmpl_index(word), want = 0;
    bool ok = true;
    editor_t built;

    if(t < 0 || r->len <= w + 1 || r->items[w]->kind != ED_CHAR || r->items[w]->ch != '(')
        return false;
    for(i = w; i < r->len; i++) { /* the first bracket is the last one's partner, or the last is a ghost */
        if(r->items[i]->kind != ED_CHAR)
            continue;
        if(r->items[i]->ch == '(')
            depth++;
        else if(r->items[i]->ch == ')' && --depth == 0 && i < r->len - 1)
            return false;
    }
    end = depth == 0 ? r->len - 1 : r->len;
    depth = 0;
    for(i = w + 1; i <= end && ok; i++) {
        const ed_node_t *c = i < end ? r->items[i] : NULL;

        if(c != NULL && c->kind == ED_CHAR) {
            if(c->ch == '(')
                depth++;
            else if(c->ch == ')')
                depth--;
            else if(depth == 0 && (c->ch == '<' || c->ch == '>' || c->ch == '=' || c->ch == CH_LE || c->ch == CH_GE || c->ch == CH_NE))
                ok = false;
        }
        if(ok && (i == end || (depth == 0 && c->kind == ED_CHAR && c->ch == ','))) {
            ok = n < 4 && i > start && (args[n] = row_copy(r, start, i, NULL, 0, NULL, NULL)) != NULL;
            n += ok;
            start = i + 1;
        }
    }
    for(i = 0; i < 4; i++)
        want += tmpls[t].call[i] >= 0; /* ncr( and derivat( aren't calls with commas */
    ok = ok && want >= 3 && (n == want || (n == 2 && t == tmpl_index("integral")));
    if(ok) { /* built on the side, so a failure keeps the typed line */
        ok = ed_init(&built) && ed_insert_call(&built, word, (const ed_row_t *const *)args, n);
        if(ok) {
            row_free(ed->root);
            ed->root = built.root;
            ed->row = built.row;
            ed->pos = built.pos;
            ed->anchor = -1;
        } else if(built.root != NULL)
            ed_free(&built);
    }
    for(i = 0; i < n; i++)
        row_free(args[i]);
    return ok;
}

static bool fold_whole(editor_t *ed);

/* commands typed out anywhere in r or the slots under it, 2sum(k,1<=k<=3) or expand(x+factor(x^2-1)), each into an ED_FUNC. the one that is all of the root row is fold_whole's */
static bool fold_inner(ed_row_t *r, bool is_root) {
    bool changed = false;
    int i, k, w, j, depth, shut;
    char word[16];
    unsigned c;

    for(i = 0; i < r->len; i++) {
        for(k = 0; k < r->items[i]->slots; k++)
            changed |= fold_inner(r->items[i]->slot[k], false);
        if(i > 0 && r->items[i - 1]->kind == ED_CHAR && is_letter(r->items[i - 1]->ch))
            continue;
        w = letter_run(r, i, word, (int)sizeof word - 1);
        if(w == 0 || i + w >= r->len || r->items[i + w]->kind != ED_CHAR || r->items[i + w]->ch != '(')
            continue;
        word[w] = '\0';
        for(c = 0; c < sizeof commands / sizeof commands[0] && strcmp(word, commands[c]) != 0; c++)
            ;
        if(c == sizeof commands / sizeof commands[0])
            continue;
        for(j = i + w, depth = 0; j < r->len; j++) { /*the partner of the (, or the end when nobody colsed it*/
            if(r->items[j]->kind == ED_CHAR && r->items[j]->ch == '(')
                depth++;
            else if(r->items[j]->kind == ED_CHAR && r->items[j]->ch == ')' && --depth == 0)
                break;
        }
        shut = j < r->len;
        if(is_root && i == 0 && (!shut || j == r->len - 1))
            continue; /*the whole line*/
        {
            ed_node_t *func = node_new(ED_FUNC, 0, commands[c]);

            if(func == NULL)
                return changed;
            while(r->len > 0 && i + w + 1 < (shut ? j : r->len)) { /*what is inside, the items after the ( up to the )*/
                row_insert(func->slot[0], func->slot[0]->len, row_remove(r, i + w + 1));
                if(shut)
                    j--;
            }
            if(shut)
                node_free(row_remove(r, i + w + 1)); /*the )*/
            for(k = 0; k <= w; k++) /*the word and the (*/
                node_free(row_remove(r, i));
            row_insert(r, i, func);
            fold_inner(func->slot[0], false); /*expand(sum(...)) went in as typed*/
            changed = true;
        }
    }
    return changed;
}

/* a command typed out, solve(2x=6,x) with the brackets typed too, folded into the
   one ED_FUNC item the folders insert, so ed_command() and the history see the
   same thing either way. the brackets that are the whole line first, then the ones inside */
bool ed_fold_command(editor_t *ed) {
    bool whole = fold_whole(ed), inner = fold_inner(ed->root, true);

    if(inner) {
        ed->row = ed->root;
        ed->pos = ed->root->len;
        ed->anchor = -1;
    }
    return whole || inner;
}

static bool fold_whole(editor_t *ed) {
    ed_row_t *r = ed->root, *slot;
    char word[16];
    int w = letter_run(r, 0, word, (int)sizeof word - 1), i, depth = 0, inside, shut;
    unsigned c;
    ed_node_t *func;

    word[w] = '\0';
    if(w == 0 || r->len <= w)
        return false;
    if(fold_call(ed, word, w))
        return true;
    for(c = 0; c < sizeof commands / sizeof commands[0]; c++)
        if(strcmp(word, commands[c]) == 0)
            break;
    if(c == sizeof commands / sizeof commands[0])
        return false;

    /* the word, then one bracket template holding everything (an answer pasted
       back, or ( around a selection). it only needs to change kind */
    if(w + 1 == r->len && r->items[w]->kind == ED_PARENS) {
        ed_node_t *n = r->items[w];

        n->kind = ED_FUNC;
        strncpy(n->name, commands[c], sizeof n->name - 1);
        while(w-- > 0)
            node_free(row_remove(r, 0));
        ed->row = r;
        ed->pos = r->len;
        ed->anchor = -1;
        return true;
    }

    /* typed brackets */
    if(r->items[w]->kind != ED_CHAR || r->items[w]->ch != '(')
        return false;
    /* the first bracket has to be the last one's partner, expand(x)+expand(y) isn't
       one. or nobody closed it, then its ghost ) is at the end and it still counts */
    for(i = w; i < r->len; i++) {
        if(r->items[i]->kind != ED_CHAR)
            continue;
        if(r->items[i]->ch == '(')
            depth++;
        else if(r->items[i]->ch == ')' && --depth == 0 && i < r->len - 1)
            return false;
    }
    shut = depth == 0 ? 1 : 0;

    func = node_new(ED_FUNC, 0, commands[c]);
    if(func == NULL)
        return false;
    /* room for everything first, so the move can't run out halfway and leave
       bits in two rows */
    slot = func->slot[0];
    inside = r->len - w - 1 - shut;
    slot->items = malloc((inside > 0 ? inside : 1) * sizeof(ed_node_t *));
    if(slot->items == NULL) {
        node_free(func);
        return false;
    }
    slot->cap = inside > 0 ? inside : 1;
    while(r->len > w + 1 + shut)
        row_insert(slot, slot->len, row_remove(r, w + 1));

    /* ) before (, the other way round shifts it out from under w + 1 */
    if(shut)
        node_free(row_remove(r, w + 1));
    node_free(row_remove(r, w));
    while(w-- > 0)
        node_free(row_remove(r, 0));
    row_insert(r, 0, func);
    ed->row = r;
    ed->pos = r->len;
    ed->anchor = -1;
    return true;
}

/* rows as bytes (editor.h). a row is its length then its items, an item is its
   kind, a character for ED_CHAR, the name for ED_FUNC (length first), then each
   slot as a row. nothing clever, it's a few hundred bytes a line */

typedef struct {
    unsigned char *p;
    size_t left;
    bool bad;
} bytes_t;

static void put_byte(bytes_t *b, unsigned char c) {
    if(b->left == 0) {
        b->bad = true;
        return;
    }
    *b->p++ = c;
    b->left--;
}

static void save_row(bytes_t *b, const ed_row_t *r) {
    int i, s;

    if(r->len > 255) {
        b->bad = true;
        return;
    }
    put_byte(b, (unsigned char)r->len);
    for(i = 0; i < r->len && !b->bad; i++) {
        const ed_node_t *n = r->items[i];

        put_byte(b, (unsigned char)n->kind);
        if(n->kind == ED_CHAR) {
            put_byte(b, (unsigned char)n->ch);
        } else if(n->kind == ED_FUNC || n->kind == ED_TMPL) {
            size_t len = strlen(n->name);

            put_byte(b, (unsigned char)len);
            for(s = 0; s < (int)len; s++)
                put_byte(b, (unsigned char)n->name[s]);
        }
        for(s = 0; s < n->slots; s++)
            save_row(b, n->slot[s]);
    }
}

size_t ed_row_save(const ed_row_t *r, unsigned char *buf, size_t max) {
    bytes_t b = { buf, max, false };

    save_row(&b, r);
    return b.bad ? 0 : (size_t)(b.p - buf);
}

typedef struct {
    const unsigned char *p;
    size_t left;
} reader_t;

/* -1 when the bytes run out, so a cut-off appvar can't walk off the end */
static int get_byte(reader_t *rd) {
    if(rd->left == 0)
        return -1;
    rd->left--;
    return *rd->p++;
}

/* fills r (made by the caller) from the bytes. false on anything off, the caller
   frees what got built */
static bool load_row(reader_t *rd, ed_row_t *r) {
    int len = get_byte(rd), i, s;

    if(len < 0)
        return false;
    for(i = 0; i < len; i++) {
        int kind = get_byte(rd), ch = 0;
        char name[sizeof ((ed_node_t *)0)->name] = { 0 };
        ed_node_t *n;

        if(kind < 0 || kind > ED_TMPL)
            return false;
        if(kind == ED_CHAR) {
            ch = get_byte(rd);
            if(ch <= 0)
                return false;
        } else if(kind == ED_FUNC || kind == ED_TMPL) {
            int nl = get_byte(rd);

            if(nl <= 0 || nl >= (int)sizeof name)
                return false;
            for(s = 0; s < nl; s++) {
                int c = get_byte(rd);

                if(c <= 0)
                    return false;
                name[s] = (char)c;
            }
        }
        n = node_new((ed_kind_t)kind, (char)ch, kind == ED_FUNC || kind == ED_TMPL ? name : NULL);
        if(n == NULL || !row_insert(r, r->len, n)) {
            node_free(n);
            return false;
        }
        for(s = 0; s < n->slots; s++)
            if(!load_row(rd, n->slot[s]))
                return false;
    }
    return true;
}

ed_row_t *ed_row_load(const unsigned char *buf, size_t n, size_t *used) {
    reader_t rd = { buf, n };
    ed_row_t *r = row_new(NULL, 0);

    if(r == NULL)
        return NULL;
    if(!load_row(&rd, r)) {
        row_free(r);
        return NULL;
    }
    if(used != NULL)
        *used = n - rd.left;
    return r;
}

int ed_row_word(const ed_row_t *r, int from, char *buf, int max) {
    int n = letter_run(r, from, buf, max);

    if(from + n != r->len)
        return -1;
    buf[n] = '\0';
    return n;
}

int ed_row_length(const ed_row_t *r) {
    return r->len;
}

int ed_row_definition(const ed_row_t *r, char *name, int max, char *param) {
    int n = letter_run(r, 0, name, max), at;

    if(n == 0 || n >= r->len)
        return -1;
    name[n] = '\0';
    at = n;
    if(at + 4 > r->len)
        return -1;
    if(!(r->items[at]->kind == ED_CHAR && r->items[at]->ch == '(')
       || !(r->items[at + 1]->kind == ED_CHAR && is_letter(r->items[at + 1]->ch))
       || !(r->items[at + 2]->kind == ED_CHAR && r->items[at + 2]->ch == ')')
       || !(r->items[at + 3]->kind == ED_CHAR && r->items[at + 3]->ch == '='))
        return -1;
    *param = (char)(r->items[at + 1]->ch | 0x20);
    return at + 4;
}

int ed_row_call(const ed_row_t *r, const char *fn, char *arg, int max) {
    int fl = (int)strlen(fn), n, at;
    char word[16];

    if(fl >= (int)sizeof word || letter_run(r, 0, word, fl + 1) < fl || strncmp(word, fn, (size_t)fl) != 0)
        return -1;
    at = fl;
    if(at + 2 > r->len || !(r->items[at]->kind == ED_CHAR && r->items[at]->ch == '('))
        return -1;
    n = letter_run(r, at + 1, arg, max);
    if(n == 0 || at + 1 + n + 1 != r->len || !(r->items[r->len - 1]->kind == ED_CHAR && r->items[r->len - 1]->ch == ')'))
        return -1;
    arg[n] = '\0';
    return n;
}

bool ed_row_reaches(const ed_row_t *r, const ed_row_t *target) {
    int i;

    for(i = 0; i < r->len; ) {
        char letters[32];
        int n = letter_run(r, i, letters, (int)sizeof letters), k;
        ed_name_t nm;

        if(n == 0) {
            const ed_node_t *node = r->items[i];
            int s;

            for(s = 0; s < node->slots; s++)
                if(node->slot[s] != NULL && ed_row_reaches(node->slot[s], target))
                    return true;
            i++;
            continue;
        }
        for(k = 0; k < n; k += nm.len) {
            bool was = in_ans, reaches;

            next_name(letters, k, n, &nm);
            if(nm.row == NULL)
                continue;
            in_ans = in_ans || nm.row == ans_row();
            reaches = nm.row == target || ed_row_reaches(nm.row, target);
            in_ans = was;
            if(reaches)
                return true;
        }
        i += n;
    }
    return false;
}

/* drawing */

typedef struct {
    const editor_t *ed;
    bool cursor;
    int frac_depth;
    const ed_node_t *tmpl; /* the template the cursor is in (or inside a box of), its boxes get outlines */
    const ed_row_t *active; /* its box with the cursor in it */
} lay_t;

static box_t *lay_row(lay_t *l, const ed_row_t *r, unsigned char level);

/* takes the last child off a box (the base for an exponent) */
static box_t *pop_last(box_t *row) {
    box_t **p, *last;

    if(row == NULL || row->child == NULL)
        return NULL;
    for(p = &row->child; (*p)->next != NULL; p = &(*p)->next);
    last = *p;
    *p = NULL;
    return last;
}

static box_t *pair(box_kind_t kind, box_t *a, box_t *b, unsigned char level) {
    box_t *box = layout_box(kind, level);

    layout_add(box, a);
    layout_add(box, b);
    return box;
}

static box_t *spaced(const char *text, unsigned char level) {
    box_t *row = layout_box(BOX_ROW, level);

    layout_add(row, layout_space(LAYOUT_SPACE(level)));
    layout_add(row, layout_text(text, level));
    layout_add(row, layout_space(LAYOUT_SPACE(level)));
    return row;
}

static box_t *lay_char(char c, unsigned char level) {
    char s[2] = { c, '\0' };

    switch(c) {
    case '+': case ED_SUB: case '=': case '<': case '>': case CH_LE: case CH_GE: case CH_NE: case CH_STO:
        return spaced(s, level);
    case ED_NEG:
        s[0] = CH_MINUS;
        break;
    case ED_TIMES:
        s[0] = CH_CDOT;
        break;
    case ED_SCI:
        s[0] = 'E';
        break;
    default:
        break;
    }
    return layout_text(s, level);
}

static box_t *lay_func(lay_t *l, const ed_node_t *n, unsigned char level) {
    static const char *const inverses[] = { "asin", "acos", "atan", "acot", "asec", "acsc", "asinh", "acosh", "atanh" };
    box_t *row = layout_box(BOX_ROW, level), *head;
    unsigned i;

    if(strcmp(n->name, "deriv") == 0) {
        layout_add(row, pair(BOX_FRAC, layout_text("d", level), layout_text("dx", level), level));
        layout_add(row, pair(BOX_PARENS, lay_row(l, n->slot[0], level), NULL, level));
        return row;
    }

    /* asin -> sin^-1 */
    head = layout_text(n->name, level);
    for(i = 0; i < sizeof inverses / sizeof inverses[0]; i++) {
        if(strcmp(n->name, inverses[i]) == 0) {
            char minus_one[3] = { CH_MINUS, '1', '\0' };

            layout_free(head);
            head = pair(BOX_SUP, layout_text(n->name + 1, level), layout_text(minus_one, level + 1), level);
            break;
        }
    }

    layout_add(row, head);
    layout_add(row, pair(BOX_PARENS, lay_row(l, n->slot[0], level), NULL, level));
    return row;
}

/* integral, limit, sum, product and d/dx at a point the way the engine's answers draw them (render/ast_boxes.c) */
static box_t *lay_tmpl(lay_t *l, const ed_node_t *n, unsigned char level) {
    box_t *out = layout_box(BOX_ROW, level), *sign, *body, *low;
    char arrow[2] = { CH_ARROW, '\0' };

    if(strcmp(n->name, "integral") == 0) {
        sign = layout_box(BOX_INTEGRAL, level);
        body = layout_box(BOX_ROW, level);
        layout_add(body, lay_row(l, n->slot[INT_BODY], level));
        layout_add(body, layout_space(2));
        layout_add(body, layout_text("d", level));
        layout_add(body, lay_row(l, n->slot[INT_VAR], level));
        layout_add(sign, body);
        /* both limts or neither. an antiderivative that's been run has no empty boxes */
        if(l->cursor || n->slot[INT_LO]->len > 0 || n->slot[INT_HI]->len > 0) {
            layout_add(sign, lay_row(l, n->slot[INT_HI], level + 1));
            layout_add(sign, lay_row(l, n->slot[INT_LO], level + 1));
        }
        layout_add(out, sign);
    } else if(strcmp(n->name, "limit") == 0) {
        low = layout_box(BOX_ROW, level + 1);
        layout_add(low, lay_row(l, n->slot[LIM_VAR], level + 1));
        layout_add(low, layout_text(arrow, level + 1));
        layout_add(low, lay_row(l, n->slot[LIM_TO], level + 1));
        layout_add(out, pair(BOX_SUB, layout_text("lim", level), low, level));
        layout_add(out, pair(BOX_PARENS, lay_row(l, n->slot[LIM_BODY], level), NULL, level));
    } else if(strcmp(n->name, "ncr") == 0) {
        /* n over r with no bar, in brackets */
        box_t *stack = pair(BOX_FRAC, lay_row(l, n->slot[NCR_N], level), lay_row(l, n->slot[NCR_R], level), level);

        if(stack != NULL)
            stack->style = 1;
        layout_add(out, pair(BOX_PARENS, stack, NULL, level));
    } else if(strcmp(n->name, "derivat") == 0) {
        layout_add(out, pair(BOX_FRAC, layout_text("d", level), layout_text("dx", level), level));
        layout_add(out, pair(BOX_PARENS, lay_row(l, n->slot[DER_BODY], level), NULL, level));
        layout_add(out, pair(BOX_SUB, layout_text("|", level), lay_row(l, n->slot[DER_AT], level + 1), level));
    } else {
        sign = layout_box(BOX_SUM, level);
        if(strcmp(n->name, "product") == 0)
            sign->style = 1; /* the pi sign instead of the sigma */
        layout_add(sign, lay_row(l, n->slot[SUM_BODY], level));
        layout_add(sign, lay_row(l, n->slot[SUM_HI], level + 1));
        low = layout_box(BOX_ROW, level + 1);
        layout_add(low, lay_row(l, n->slot[SUM_VAR], level + 1));
        layout_add(low, layout_space(LAYOUT_SPACE(1)));
        layout_add(low, layout_text("=", level + 1));
        layout_add(low, layout_space(LAYOUT_SPACE(1)));
        layout_add(low, lay_row(l, n->slot[SUM_LO], level + 1));
        layout_add(sign, low);
        layout_add(out, sign);
    }
    return out;
}

static box_t *lay_node(lay_t *l, const ed_node_t *n, box_t *row, unsigned char level) {
    switch(n->kind) {
    case ED_CHAR:
        return lay_char(n->ch, level);

    case ED_FRAC: {
        unsigned char inner = l->frac_depth > 0 ? level + 1 : level;
        box_t *num, *den;

        l->frac_depth++;
        num = lay_row(l, n->slot[0], inner);
        den = lay_row(l, n->slot[1], inner);
        l->frac_depth--;
        return pair(BOX_FRAC, num, den, inner);
    }

    case ED_POW: {
        /* the base is whatever came just before. if the cursor sits between them,
           it goes inside the base, so it shows up in the right place. */
        box_t *base = pop_last(row), *exp = lay_row(l, n->slot[0], level + 1);

        if(base != NULL && base->kind == BOX_CURSOR) {
            box_t *prev = pop_last(row), *with = layout_box(BOX_ROW, level);

            layout_add(with, prev);
            layout_add(with, base);
            base = with;
        }
        if(base == NULL)
            base = layout_box(BOX_ROW, level);
        return pair(BOX_SUP, base, exp, level);
    }

    case ED_SQRT:
        return pair(BOX_ROOT, lay_row(l, n->slot[0], level), NULL, level);

    case ED_NROOT:
        return pair(BOX_ROOT, lay_row(l, n->slot[1], level), lay_row(l, n->slot[0], level + 1), level);

    case ED_PARENS:
        return pair(BOX_PARENS, lay_row(l, n->slot[0], level), NULL, level);

    case ED_ABS:
        return pair(BOX_ABS, lay_row(l, n->slot[0], level), NULL, level);

    case ED_FUNC:
        return lay_func(l, n, level);

    case ED_LOGB: {
        box_t *out = layout_box(BOX_ROW, level);

        layout_add(out, pair(BOX_SUB, layout_text("log", level), lay_row(l, n->slot[0], level + 1), level));
        layout_add(out, pair(BOX_PARENS, lay_row(l, n->slot[1], level), NULL, level));
        return out;
    }

    case ED_TMPL:
        return lay_tmpl(l, n, level);
    }
    return NULL;
}

/* one item with its cursor and highlight. pulled out so a name that's showing as
   letters again can draw them one by one */
static void lay_item(lay_t *l, const ed_row_t *r, int i, box_t *row, unsigned char level, bool here) {
    box_t *item;

    if(here && l->ed->pos == i)
        layout_add(row, layout_box(BOX_CURSOR, level));
    item = lay_node(l, r->items[i], row, level);

    /* each selected item gets its own highlight, so an exponent still finds
       its base as the last box in the row */
    if(here && ed_has_selection(l->ed) && i >= sel_start(l->ed) && i < sel_end(l->ed)) {
        box_t *sel = layout_box(BOX_SELECT, level);

        layout_add(sel, item);
        item = sel;
    }
    layout_add(row, item);
}

/* strictly, the cursor sitting on either edge of a name doesn't open it up */
static bool between(int x, int from, int to) {
    return x > from && x < to;
}

static void lay_range(lay_t *l, const ed_row_t *r, int start, int end, box_t *row, unsigned char level);

/*
    a ( and everything up to its ) as one bracket box, so typed brackets grow
    around a fraction like the template ones do. a ( nobody closed takes the rest
    of the range and its ) is a ghost, drawn dim while you're typing (the export
    closes it in the same spot, see put_row). returns where to carry on
*/
static int lay_group(lay_t *l, const ed_row_t *r, int open, int end, box_t *row, unsigned char level,
                     bool here, bool *ghost) {
    box_t *inner = layout_box(BOX_ROW, level), *b;
    int close, depth = 0;

    for(close = open + 1; close < end; close++) {
        const ed_node_t *c = r->items[close];

        if(c->kind != ED_CHAR)
            continue;
        if(c->ch == '(')
            depth++;
        else if(c->ch == ')' && depth-- == 0)
            break;
    }
    *ghost = close >= end;

    if(here && l->ed->pos == open)
        layout_add(row, layout_box(BOX_CURSOR, level));
    lay_range(l, r, open + 1, close, inner, level);
    b = pair(BOX_PARENS, inner, NULL, level);
    /* the history just gets a normal ), it was closed there when it ran */
    if(b != NULL && *ghost && l->cursor)
        b->aux = 1;

    if(b != NULL && here && ed_has_selection(l->ed) && open >= sel_start(l->ed)
       && sel_end(l->ed) >= close + (*ghost ? 0 : 1)) {
        box_t *sel = layout_box(BOX_SELECT, level);

        layout_add(sel, b);
        b = sel;
    }
    layout_add(row, b);
    return *ghost ? end : close + 1;
}

/* items [start, end) of r into row */
static void lay_range(lay_t *l, const ed_row_t *r, int start, int end, box_t *row, unsigned char level) {
    bool here = l->cursor && l->ed->row == r;
    bool sel = here && ed_has_selection(l->ed);
    bool ghost = false;
    int i;

    for(i = start; i < end; ) {
        char letters[32];
        int n = letter_run(r, i, letters, (int)sizeof letters), k;
        ed_name_t nm;

        if(n == 0 && r->items[i]->kind == ED_CHAR && r->items[i]->ch == '(') {
            i = lay_group(l, r, i, end, row, level, here, &ghost);
            continue;
        }
        if(n == 0) {
            lay_item(l, r, i, row, level, here);
            i++;
            continue;
        }

        /* a run of letters is drawn as its names, each one a single box, bold if it
           has a value. with the cursor or a selection edge inside a name it's
           letters again, so you can see where you are (on the way to sin it goes
           through "si" with a bold i, whatever) */
        for(k = 0; k < n; k += nm.len) {
            int from = i + k, to, j;
            char text[32];
            box_t *b;
            bool curly;

            next_name(letters, k, n, &nm);
            to = from + nm.len;
            /* an f with a bracket after it is the function, drawn curly */
            curly = nm.len == 1 && nm.shown == NULL && letters[k] == 'f' && k + 1 == n && i + n < r->len
                    && r->items[i + n]->kind == ED_CHAR && r->items[i + n]->ch == '(';
            if(nm.len == 1 && nm.shown == NULL && !nm.bold && !curly) {
                lay_item(l, r, from, row, level, here);   /* just a letter */
                continue;
            }
            if(here && (between(l->ed->pos, from, to)
                        || (sel && (between(sel_start(l->ed), from, to) || between(sel_end(l->ed), from, to))))) {
                for(j = from; j < to; j++)
                    lay_item(l, r, j, row, level, here);
                continue;
            }

            if(here && l->ed->pos == from)
                layout_add(row, layout_box(BOX_CURSOR, level));
            if(nm.shown != NULL) {
                strcpy(text, nm.shown);
            } else if(curly) {
                text[0] = CH_FUNC;
                text[1] = '\0';
            } else {
                memcpy(text, letters + k, (size_t)nm.len);
                text[nm.len] = '\0';
            }
            b = layout_text(text, level);
            if(b != NULL && nm.bold)
                b->style = STYLE_BOLD;
            if(b != NULL && sel && from >= sel_start(l->ed) && to <= sel_end(l->ed)) {
                box_t *s = layout_box(BOX_SELECT, level);

                layout_add(s, b);
                b = s;
            }
            layout_add(row, b);
        }
        i += n;
    }

    /* after a ghost group the cursor's already in it, in front of the ghost */
    if(here && l->ed->pos == end && !ghost)
        layout_add(row, layout_box(BOX_CURSOR, level));
}

static box_t *lay_row(lay_t *l, const ed_row_t *r, unsigned char level) {
    box_t *row = layout_box(BOX_ROW, level);

    lay_range(l, r, 0, r->len, row, level);

    /* an empty slot shows a box to fill (not the empty input line itself) */
    if(r->len == 0 && r->parent != NULL)
        layout_add(row, layout_box(BOX_SLOT, level));

    /* the boxes of the template you're in are outlined */
    if(l->tmpl != NULL && r->parent == l->tmpl) {
        box_t *field = layout_box(BOX_FIELD, level);

        layout_add(field, row);
        if(field != NULL)
            field->style = r == l->active;
        return field;
    }
    return row;
}

/* a row on its own, no cursor or selection so there's no editor to look at */
box_t *ed_row_layout(const ed_row_t *row, const layout_font_t *font) {
    lay_t l = { NULL, false, 0, NULL, NULL };
    box_t *b = lay_row(&l, row, 0);

    if(b != NULL)
        layout_finish(b, font);
    return b;
}

box_t *ed_layout(const editor_t *ed, const layout_font_t *font, bool cursor) {
    lay_t l = { ed, cursor, 0, NULL, NULL };
    const ed_row_t *r;
    box_t *b;

    for(r = cursor ? ed->row : NULL; r != NULL && r->parent != NULL; r = r->parent->in) /* the nearest template round the cursor */
        if(r->parent->kind == ED_TMPL) {
            l.tmpl = r->parent;
            l.active = r;
            break;
        }
    b = lay_row(&l, ed->root, 0);

    if(b != NULL)
        layout_finish(b, font);
    return b;
}
