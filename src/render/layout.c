#include "layout.h"

#include <string.h>

/* measure() sizes every box bottom-up and places its children */

static bool oom; /* set when malloc fails */

void layout_fail(void) { oom = true; }

bool layout_oom(bool clear) {
    bool was = oom;

    if(clear)
        oom = false;
    return was;
}

/* making boxes */

static box_t *new_box(box_kind_t kind, unsigned char level) {
    box_t *b = calloc(1, sizeof(box_t));

    if(b == NULL) {
        oom = true;
        return NULL;
    }

    b->kind = kind;
    b->level = level;
    return b;
}

static box_t *new_text(const char *text, unsigned char level) {
    box_t *b = new_box(BOX_TEXT, level);

    if(b == NULL)
        return NULL;

    b->text = malloc(strlen(text) + 1);
    if(b->text == NULL) {
        free(b);
        oom = true;
        return NULL;
    }

    strcpy(b->text, text);
    return b;
}

static box_t *new_space(int width) {
    box_t *b = new_box(BOX_SPACE, 0);

    if(b != NULL)
        b->width = width;
    return b;
}

/* either can be NULL after an out-of-memory. */
static void add(box_t *parent, box_t *child) {
    box_t **p;

    if(child == NULL)
        return;

    if(parent == NULL) {
        layout_free(child);
        return;
    }

    for(p = &parent->child; *p != NULL; p = &(*p)->next);
    *p = child;
}

/* measuring */

#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* is there a fraction inside b, on its own line? then a fraction around it gets the
   long bar. exponents, subscripts and root indexes don't count: they're already small. */
static bool has_frac(const box_t *b) {
    const box_t *k;

    if(b->kind == BOX_FRAC)
        return true;

    if(b->kind == BOX_SUP || b->kind == BOX_SUB)
        return has_frac(b->child);  /* the base only */
    if(b->kind == BOX_ROOT || b->kind == BOX_INTEGRAL || b->kind == BOX_SUM || b->kind == BOX_EVAL)
        return has_frac(b->child); /* radicand only, or the body without the limits */

    for(k = b->child; k != NULL; k = k->next)
        if(has_frac(k))
            return true;
    return false;
}

/* what's under the editor's highlight, if it's just one thing */
static const box_t *unselected(const box_t *b) {
    return b->kind == BOX_SELECT && b->child != NULL && b->child->next == NULL ? b->child : b;
}

static bool is_dot(const box_t *b) {
    b = unselected(b);
    return b->kind == BOX_TEXT && b->text != NULL && b->text[0] == CH_CDOT && b->text[1] == '\0';
}

/* the bar runs straight into a · next to it otherwise */
static bool dot_by_frac(const box_t *a, const box_t *b) {
    return (is_dot(a) && unselected(b)->kind == BOX_FRAC) || (unselected(a)->kind == BOX_FRAC && is_dot(b));
}

/* a bracket pair somewhere in this row's boxes, a function call's included */
static bool has_bracket(const box_t *b) {
    const box_t *c;

    b = unselected(b);
    if(b->kind == BOX_PARENS || b->kind == BOX_ABS)
        return true;
    if(b->kind != BOX_ROW && b->kind != BOX_FIELD)
        return false;
    for(c = b->child; c != NULL; c = c->next)
        if(has_bracket(c))
            return true;
    return false;
}

static void measure(const layout_font_t *f, box_t *b) {
    int fi = b->size;
    box_t *k;

    for(k = b->child; k != NULL; k = k->next)
        measure(f, k);

    switch(b->kind) {
    case BOX_TEXT:
        b->width = f->text_width(b->text, b->size, b->style);
        b->ascent = f->ascent[fi];
        b->descent = f->descent[fi];
        break;

    case BOX_SPACE:
        /* width was set when it was made */
        break;

    case BOX_ROW:
    case BOX_SELECT: {
        int x = 0;
        const box_t *prev = NULL;

        /* even an empty row is a line tall */
        b->ascent = f->ascent[fi];
        b->descent = f->descent[fi];

        for(k = b->child; k != NULL; k = k->next) {
            /* the same room as round a +, the editor's cursor doesn't count as being between */
            if(prev != NULL && k->kind != BOX_CURSOR && dot_by_frac(prev, k))
                x += LAYOUT_SPACE(b->level);
            if(k->kind != BOX_CURSOR)
                prev = k;
            k->x = x;
            k->y = 0;
            x += k->width;
            b->ascent = MAX(b->ascent, k->ascent);
            b->descent = MAX(b->descent, k->descent);
        }

        b->width = x;
        break;
    }

    /* origin on the last line's baseline, since the history draws an answer from
       its baseline and the bottom line should land where a one-line answer would */
    case BOX_COL: {
        box_t *last = NULL;
        int y = 0, shift;

        /* y's go top down from 0 first, the last line's y isn't known till the end */
        b->width = 0;
        for(k = b->child; k != NULL; k = k->next) {
            if(last != NULL)
                y += COL_GAP + k->ascent;
            k->y = y;
            y += k->descent;
            b->width = MAX(b->width, k->width);
            last = k;
        }

        /* even an empty column is a line tall */
        if(last == NULL) {
            b->ascent = f->ascent[fi];
            b->descent = f->descent[fi];
            break;
        }

        shift = last->y;
        for(k = b->child; k != NULL; k = k->next) {
            k->x = b->width - k->width;
            k->y -= shift;
        }

        b->ascent = b->child->ascent - b->child->y;
        b->descent = last->descent;
        break;
    }

    case BOX_FRAC: {
        box_t *num = b->child, *den = num->next;
        bool outer = has_frac(num) || has_frac(den);
        int gap = outer ? FRAC_GAP_OUTER : FRAC_GAP;

        /* the bar sits halfway up a digit, level with the middle of a + */
        b->aux = -((f->ascent[fi] + 1) / 2);
        b->width = MAX(num->width, den->width) + 2 * (outer ? FRAC_OVERHANG_OUTER : FRAC_OVERHANG);

        num->x = (b->width - num->width) / 2;
        den->x = (b->width - den->width) / 2;
        num->y = b->aux - gap - num->descent;
        den->y = b->aux + gap + 1 + den->ascent;

        b->ascent = num->ascent - num->y;
        b->descent = den->y + den->descent;
        break;
    }

    case BOX_SUP: {
        box_t *base = b->child, *sup = base->next;
        int raise = MAX(base->ascent - sup->ascent / 2, SUP_MIN_RAISE);

        base->x = 0;
        base->y = 0;
        sup->x = base->width + SUP_GAP;
        sup->y = -raise;

        b->width = sup->x + sup->width;
        b->ascent = MAX(base->ascent, raise + sup->ascent);
        b->descent = MAX(base->descent, sup->descent - raise);
        break;
    }

    case BOX_SUB: {
        box_t *base = b->child, *sub = base->next;

        base->x = 0;
        base->y = 0;
        sub->x = base->width;
        sub->y = SUB_DROP;

        b->width = sub->x + sub->width;
        b->ascent = MAX(base->ascent, sub->ascent - SUB_DROP);
        b->descent = MAX(base->descent, SUB_DROP + sub->descent);
        break;
    }

    case BOX_ROOT: {
        box_t *rad = b->child, *index = rad->next;
        /* with an index, 2 px of room first, so 2∛x doesn't read as 2³√x */
        int lead = index != NULL ? MAX(index->width - ROOT_INDEX_W, 0) + 2 : 0;

        rad->x = lead + ROOT_SIGN_W;
        rad->y = 0;
        b->aux = -rad->ascent - ROOT_GAP - 1;

        b->width = rad->x + rad->width + ROOT_TAIL;
        b->ascent = -b->aux;
        b->descent = rad->descent;

        if(index != NULL) {
            /* bottom of the index just above the middle of the sign */
            int middle = (b->aux + b->descent) / 2;

            index->x = 2;
            index->y = middle - index->descent;
            b->ascent = MAX(b->ascent, index->ascent - index->y);
        }
        break;
    }

    case BOX_CURSOR:
        b->width = 0;
        b->ascent = f->ascent[fi];
        b->descent = f->descent[fi];
        break;

    case BOX_SLOT:
        b->width = f->text_width("0", b->size, 0) + 2;
        b->ascent = f->ascent[fi];
        b->descent = f->descent[fi];
        break;

    case BOX_INTEGRAL: {
        box_t *body = b->child, *upper = body->next, *lower = upper != NULL ? upper->next : NULL;
        int x = INTEGRAL_W, a = MAX(body->ascent, f->ascent[fi]), d = MAX(body->descent, f->descent[fi]);

        if(upper != NULL && lower != NULL) {
            int need = upper->ascent + upper->descent + lower->ascent + lower->descent + 1;

            if(need > a + d) { /* both limits have to fit down the sign */
                a += (need - a - d + 1) / 2;
                d = need - a;
            }
            upper->x = lower->x = x;
            upper->y = upper->ascent - a;
            lower->y = d - lower->descent;
            x += MAX(upper->width, lower->width) + 2;
        }
        body->x = x;
        body->y = 0;
        b->width = x + body->width;
        b->ascent = a + 1;
        b->descent = d + 1;
        break;
    }

    case BOX_FIELD: {
        box_t *content = b->child;

        content->x = FIELD_PAD;
        content->y = 0;
        b->width = content->width + 2 * FIELD_PAD;
        b->ascent = content->ascent + FIELD_PAD;
        b->descent = content->descent + FIELD_PAD;
        break;
    }

    case BOX_EVAL: {
        box_t *body = b->child, *upper = body->next, *lower = upper != NULL ? upper->next : NULL;
        int a = MAX(body->ascent, f->ascent[fi]) + 1, d = MAX(body->descent, f->descent[fi]) + 1;
        int x = 2 * PAREN_W + body->width;

        body->x = PAREN_W;
        body->y = 0;
        if(upper != NULL && lower != NULL) {
            int need = upper->ascent + upper->descent + lower->ascent + lower->descent + 1;

            if(need > a + d) { /* both limits have to fit down the bracket */
                a += (need - a - d + 1) / 2;
                d = need - a;
            }
            upper->x = lower->x = x;
            upper->y = upper->ascent - a;
            lower->y = d - lower->descent;
            x += MAX(upper->width, lower->width) + 1;
        }
        b->width = x;
        b->ascent = a;
        b->descent = d;
        break;
    }

    case BOX_SUM: {
        box_t *body = b->child, *upper = body->next, *lower = upper != NULL ? upper->next : NULL;
        int a = MAX(body->ascent, f->ascent[fi]) + 1, d = MAX(body->descent, f->descent[fi]) + 1;
        int col = SUM_W, x;

        if(upper != NULL && lower != NULL) {
            col = MAX(col, MAX(upper->width, lower->width));
            upper->x = (col - upper->width) / 2;
            upper->y = -a - 1 - upper->descent;
            lower->x = (col - lower->width) / 2;
            lower->y = d + 1 + lower->ascent;
        }
        x = col + 2;
        body->x = x;
        body->y = 0;
        b->width = x + body->width;
        b->aux = a;
        b->ascent = upper != NULL ? a + 1 + upper->ascent + upper->descent : a;
        b->descent = lower != NULL ? d + 1 + lower->ascent + lower->descent : d;
        break;
    }

    case BOX_PARENS:
    case BOX_ABS: {
        box_t *content = b->child;
        int side = b->kind == BOX_PARENS ? PAREN_W : ABS_W;
        /* a bracket inside counts as tall, so it carries on up each level */
        bool tall = content->ascent > f->ascent[fi] || content->descent > f->descent[fi] || has_bracket(content);

        content->x = side;
        content->y = 0;

        b->width = content->width + 2 * side;
        /* taller than a line, a pixel of room above and below */
        b->ascent = MAX(content->ascent, f->ascent[fi]) + (tall ? 1 : 0);
        b->descent = MAX(content->descent, f->descent[fi]) + (tall ? 1 : 0);
        break;
    }
    }
}

/* font sizes */

static int deepest(const box_t *b) {
    int d = 0;

    for(; b != NULL; b = b->next) {
        /* into a local first! MAX evaluates it twice, which made this exponential
           in the nesting (16 nested sin( took over 30 s on the PC, found that
           one the hard way) */
        int child = deepest(b->child), here = MAX(b->level, child);

        d = MAX(d, here);
    }
    return d;
}

static void assign_sizes(box_t *b, int base) {
    for(; b != NULL; b = b->next) {
        int size = base - b->level;

        b->size = (unsigned char)(size > 0 ? size : 0);
        assign_sizes(b->child, base);
    }
}

/* the public entry points */

void layout_finish(box_t *root, const layout_font_t *font) {
    int base;

    /* normal math at font->base, unless something nests deeper than the sizes
       below it: then a bigger base, so the deepest part is still size 0 */
    base = deepest(root);
    base = MAX(font->base, base);
    if(base > font->sizes - 1)
        base = font->sizes - 1;
    assign_sizes(root, base);

    measure(font, root);
}

box_t *layout_box(box_kind_t kind, unsigned char level) { return new_box(kind, level); }
box_t *layout_text(const char *text, unsigned char level) { return new_text(text, level); }
box_t *layout_space(int width) { return new_space(width); }
void layout_add(box_t *parent, box_t *child) { add(parent, child); }

/* a copy of b and what's inside it, no siblings. NULL when out of memory */
static box_t *box_copy(const box_t *b) {
    box_t *c = malloc(sizeof(box_t)), *last = NULL, *k;
    const box_t *src;

    if(c == NULL)
        return NULL;
    *c = *b;
    c->next = NULL;
    c->child = NULL;
    c->text = NULL;
    if(b->text != NULL) {
        if((c->text = malloc(strlen(b->text) + 1)) == NULL) {
            free(c);
            return NULL;
        }
        strcpy(c->text, b->text);
    }
    for(src = b->child; src != NULL; src = src->next) {
        if((k = box_copy(src)) == NULL) {
            layout_free(c);
            return NULL;
        }
        if(last == NULL)
            c->child = k;
        else
            last->next = k;
        last = k;
    }
    return c;
}

/* a gap then + or - */
static bool breaks_before(const box_t *c) {
    return c->kind == BOX_SPACE && c->next != NULL && c->next->kind == BOX_TEXT && c->next->text != NULL
           && (c->next->text[0] == '+' || c->next->text[0] == CH_MINUS) && c->next->text[1] == '\0';
}

box_t *layout_wrapped(const box_t *b, int max, const layout_font_t *font) {
    const box_t *c, *from, *to;
    box_t *col, *line = NULL, *k;
    int line_w = 0, w;

    if(b->kind != BOX_ROW || b->width <= max || max <= 0)
        return NULL;
    if((col = layout_box(BOX_COL, b->level)) == NULL)
        return NULL;
    /* a term and the + or - before it go together, a line only breaks between those */
    for(from = b->child; from != NULL; from = to) {
        for(to = from->next; to != NULL && !breaks_before(to); to = to->next)
            ;
        w = (to != NULL ? to->x : b->width) - from->x;
        if(line != NULL && line_w + w > max) {
            layout_add(col, line);
            line = NULL;
            line_w = 0;
        }
        if(line == NULL && (line = layout_box(BOX_ROW, b->level)) == NULL)
            goto oom;
        for(c = from; c != to; c = c->next) {
            if(line_w == 0 && breaks_before(c)) /* the gap goes, a line starts with its + or - */
                continue;
            if((k = box_copy(c)) == NULL)
                goto oom;
            layout_add(line, k);
        }
        line_w += w;
    }
    if(line != NULL)
        layout_add(col, line);
    if(col->child == NULL || col->child->next == NULL) { /* it didn't come to two lines */
        layout_free(col);
        return NULL;
    }
    layout_finish(col, font);
    return col;
oom:
    layout_free(line);
    layout_free(col);
    return NULL;
}

bool layout_cursor(const box_t *b, int x, int y, int *cx, int *cy) {
    const box_t *k;

    x += b->x;
    y += b->y;
    if(b->kind == BOX_CURSOR) {
        *cx = x;
        *cy = y + (b->descent - b->ascent) / 2;
        return true;
    }
    for(k = b->child; k != NULL; k = k->next)
        if(layout_cursor(k, x, y, cx, cy))
            return true;
    return false;
}

void layout_free(box_t *b) {
    while(b != NULL) {
        box_t *next = b->next;

        layout_free(b->child);
        free(b->text);
        free(b);
        b = next;
    }
}
