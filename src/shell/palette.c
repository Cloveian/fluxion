#include "palette.h"

#ifdef SCREEN_RESIZABLE

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "areas.h"
#include "hover.h"
#include "menu.h"
#include "mathtext.h"
#include "menubar.h"
#include "editor/editor.h"
#include "render/draw.h"
#include "core/catalog.h"

#define QUERY_MAX   60
#define RES_MAX     64
#define SHOWN_MAX   8   /* rows at once */
#define BOX_W_MAX   460
#define EMPTY_SCORE 5   /* nothing typed yet, every row is as good as the next */

typedef struct {
    const item_t *item; /* a catalog item, or NULL for a menu entry */
    int entry;          /* its index in the menu bar's list */
    int score;
} res_t;

static bool open;
static char query[QUERY_MAX + 1];
static int qlen;
static res_t res[RES_MAX];
static int nres, sel, top;
static const char *args; /* into query, text after a command's word */

static void lowercase(char *s) {
    for(; *s != '\0'; s++)
        *s = (char)tolower((unsigned char)*s);
}

/* how well label, word and help fit what's typed, lower is better, -1 for not at all. every space separated term has to be somewhere, the first one sets the rank */
static int rank(const char *label, const char *word, const char *help) {
    char hay[256], lab[64], wrd[48], terms[QUERY_MAX + 1];
    char *t;
    int first = -1;

    if(qlen == 0)
        return EMPTY_SCORE;
    snprintf(hay, sizeof hay, "%s %s %s", label, word != NULL ? word : "", help != NULL ? help : "");
    snprintf(lab, sizeof lab, "%s", label);
    snprintf(wrd, sizeof wrd, "%s", word != NULL ? word : "");
    lowercase(hay);
    lowercase(lab);
    lowercase(wrd);
    memcpy(terms, query, sizeof terms);
    lowercase(terms);
    for(t = strtok(terms, " "); t != NULL; t = strtok(NULL, " ")) {
        size_t n = strlen(t);

        if(strstr(hay, t) == NULL)
            return -1;
        if(first < 0)
            first = strcmp(wrd, t) == 0 ? 0 : wrd[0] != '\0' && strncmp(wrd, t, n) == 0 ? 1
                  : strncmp(lab, t, n) == 0 ? 2 : strstr(lab, t) != NULL || strstr(wrd, t) != NULL ? 3 : 4;
    }
    return first < 0 ? EMPTY_SCORE : first;
}

/* in at its rank, after the ones that are as good */
static void add(const item_t *it, int entry, int score) {
    int at = nres, i;

    if(score < 0 || nres == RES_MAX)
        return;
    while(at > 0 && res[at - 1].score > score)
        at--;
    for(i = nres; i > at; i--)
        res[i] = res[i - 1];
    res[at].item = it;
    res[at].entry = entry;
    res[at].score = score;
    nres++;
}

/* "expand (x+1)^2", first word a command and the rest goes in it. sets args */
static bool command_with_args(void) {
    const char *sp = strchr(query, ' ');
    size_t n;
    int i;

    args = NULL;
    if(sp == NULL || sp[1] == '\0')
        return false;
    n = (size_t)(sp - query);
    for(i = 0; i < (int)catalog_count; i++) {
        const item_t *it = catalog[i];
        size_t k;

        if(it->word == NULL || strlen(it->word) != n || it->kind == ITEM_FOLDER || it->kind == ITEM_SOFTKEY || it->kind == ITEM_SETTING || it->kind == ITEM_CHAR)
            continue;
        for(k = 0; k < n && tolower((unsigned char)query[k]) == it->word[k]; k++)
            ;
        if(k == n) {
            add(it, -1, 0);
            args = sp + 1;
        }
    }
    return args != NULL;
}

static void search(void) {
    char label[48], keys[24];
    action_t a;
    int i;

    nres = 0;
    if(command_with_args()) {
        sel = top = 0;
        return;
    }
    for(i = 0; i < menubar_entry_count(); i++)
        if(menubar_entry(i, label, sizeof label, &a, keys, sizeof keys))
            add(NULL, i, rank(label, NULL, NULL));
    for(i = 0; i < (int)catalog_count; i++) {
        const item_t *it = catalog[i];

        if(it->kind == ITEM_FOLDER || it->kind == ITEM_SOFTKEY || (it->word == NULL && it->kind == ITEM_CHAR))
            continue;
        add(it, -1, rank(it->label, it->word, it->help));
    }
    sel = top = 0;
}

bool palette_is_open(void) {
    return open;
}

void palette_open(void) {
    menubar_close();
    menu_close();
    open = true;
    qlen = 0;
    query[0] = '\0';
    search();
}

void palette_close(void) {
    open = false;
}

/* does the picked row */
static bool pick(int n, action_t *run) {
    char label[48], keys[24];

    if(n < 0 || n >= nres)
        return false;
    open = false;
    if(res[n].item != NULL) {
        if(!menu_pick(res[n].item) || args == NULL)
            return false;
        run->op = A_TEXT;
        run->n = 0;
        run->s = args;
        run->m = 0;
        return true;
    }
    return menubar_entry(res[n].entry, label, sizeof label, run, keys, sizeof keys);
}

/* key as the plain char it types into the search, 0 for none. signs only after a space (arguments) */
static char typed_char(action_t a) {
    bool in_args = strchr(query, ' ') != NULL;
    int c = a.n;

    if(a.op == A_TEMPLATE)
        return in_args && a.n == ED_POW ? '^' : '\0';
    if(c == ED_PLUS) c = '+';
    else if(c == ED_SUB || c == ED_NEG) c = '-';
    else if(c == ED_TIMES) c = '*';
    else if(c == ED_DIVIDE) c = '/';
    if(c <= 0 || c >= 0x80)
        return '\0';
    if(isalnum(c) || c == ' ' || c == '.')
        return (char)c;
    return in_args && strchr("+-*/(),=<>!%", c) != NULL ? (char)c : '\0';
}

bool palette_act(action_t a, action_t *run) {
    switch(a.op) {
    case A_CHAR: case A_TEMPLATE: {
        char c = typed_char(a);

        if(c != '\0' && qlen < QUERY_MAX) {
            query[qlen++] = c;
            query[qlen] = '\0';
            search();
        }
        break;
    }
    case A_BACKSPACE: case A_CLEAR:
        if(qlen > 0) {
            query[--qlen] = '\0';
            search();
        } else if(a.op == A_CLEAR) {
            open = false;
        }
        break;
    case A_CLEAR_LINE:
        qlen = 0;
        query[0] = '\0';
        search();
        break;
    case A_UP:   if(nres > 0) sel = (sel + nres - 1) % nres; break;
    case A_DOWN: if(nres > 0) sel = (sel + 1) % nres; break;
    case A_ENTER: return pick(sel, run);
    case A_ESC: case A_PALETTE:
        open = false;
        break;
    default:
        break;
    }
    return false;
}

#define ROW_PAD 6

static int row_h(void) {
    const font_t *font = draw_label_font();

    return font->ascent + font->descent + ROW_PAD;
}

/* the box, and how many result rows fit under the query */
static void geometry(int *x, int *y, int *w, int *h, int *shown) {
    int rh = row_h(), room;

    *w = areas.body.w - 24 < BOX_W_MAX ? areas.body.w - 24 : BOX_W_MAX;
    *x = areas.body.x + (areas.body.w - *w) / 2;
    *y = areas.top.y + areas.top.h + 4;
    room = (areas.keys.y - *y - 8) / rh - 1; /* the query takes a row */
    *shown = nres < SHOWN_MAX ? nres : SHOWN_MAX;
    if(*shown > room)
        *shown = room > 1 ? room : 1;
    *h = rh * (1 + *shown) + 8;
}

bool palette_click(int x, int y, action_t *a) {
    int bx, by, bw, bh, shown, row;

    a->op = A_NONE;
    a->n = 0;
    a->s = NULL;
    a->m = 0;
    if(!open)
        return false;
    geometry(&bx, &by, &bw, &bh, &shown);
    row = (y - by - 4 - row_h()) / row_h();
    if(x >= bx && x < bx + bw && y >= by + 4 + row_h() && row >= 0 && row < shown) {
        pick(top + row, a);
        return true;
    }
    if(x < bx || x >= bx + bw || y < by || y >= by + bh)
        open = false;
    return true;
}

void palette_draw(void) {
    const font_t *font = draw_label_font();
    int x, y, w, h, shown, rh = row_h(), i;
    char label[48], keys[24], shown_q[QUERY_MAX + 4];
    action_t a;

    if(!open)
        return;
    geometry(&x, &y, &w, &h, &shown);
    if(sel < top)
        top = sel;
    if(sel >= top + shown)
        top = sel - shown + 1;

    screen_color(COL_BG);
    screen_fill(x, y, w, h);
    screen_color(COL_DIM);
    draw_frame(x, y, w, h);

    /* the query */
    snprintf(shown_q, sizeof shown_q, "> %s", query);
    screen_color(COL_FG);
    draw_text(x + 8, y + 4 + (rh - font->ascent - font->descent) / 2, shown_q, font);
    screen_color(COL_ACCENT);
    screen_vline(x + 8 + draw_text_width(shown_q, font) + 1, y + 6, rh - 4);
    if(nres == 0) {
        screen_color(COL_DIM);
        draw_text(x + 8, y + 4 + rh + (rh - font->ascent - font->descent) / 2, "nothing matches", font);
    }
    screen_color(COL_DIM);
    screen_hline(x + 4, y + 4 + rh - 1, w - 8);

    for(i = 0; i < shown; i++) {
        int n = top + i, ry = y + 4 + rh * (i + 1), text_y = ry + (rh - font->ascent - font->descent) / 2;
        const char *tag = "";
        bool can = true;

        if(res[n].item != NULL) {
            snprintf(label, sizeof label, "%s", res[n].item->label);
            can = res[n].item->kind == ITEM_SETTING || menu_can(res[n].item);
        } else {
            menubar_entry(res[n].entry, label, sizeof label, &a, keys, sizeof keys);
            tag = keys;
        }
        if(n == sel) {
            screen_color(COL_ACCENT);
            screen_fill(x + 1, ry, w - 2, rh);
            screen_color(COL_BG);
        } else {
            if(hover_in(x + 1, ry, w - 2, rh)) {
                screen_color(COL_SELECT);
                screen_fill(x + 1, ry, w - 2, rh);
            }
            screen_color(can ? COL_FG : COL_DIM);
        }
        draw_text(x + 8, text_y, label, font);
        if(n != sel)
            screen_color(COL_DIM);
        if(res[n].item != NULL) { /* a line of what it does, cut where the box ends */
            char help[96];
            int from = x + 8 + draw_text_width(label, font) + 16;

            mathtext_glyphs(help, sizeof help, res[n].item->help != NULL ? res[n].item->help : "");
            screen_clip(from, ry, x + w - 4 - from, rh);
            draw_text(from, text_y, help, font);
            screen_unclip();
        } else {
            draw_text(x + w - 8 - draw_text_width(tag, font), text_y, tag, font);
        }
    }
}

#endif
