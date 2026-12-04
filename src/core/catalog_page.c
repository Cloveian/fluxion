#include "core/catalog_page.h"
#include "core/core.h"
#include "core/host.h"
#include "core/numval.h"
#include "core/pick.h"
#include "core/usage.h"
#include "core/work.h"
#include "core/catalog.h"
#include "core/page.h"

#include <string.h>

/* the Catalog page, [2nd][0] like the TI. everything you can type, under the
   same folders as the soft keys, then the plain keys a-z, then all of it a-z
   again, a page each. the keys for it on the right and what it does at the bottom. enter
   types it */

/* catalog indexes, plus 200+k for folder k's header, 255 for the keys one and
   254 for All. All has everything a second time */
#define CAT_FOLDER  200
#define CAT_ALL     254
#define CAT_KEYS    255

#define CAT_ROWS_MAX 460 /* every item once in its folders, once in Keys at most and once in All, and the headers */
static unsigned char cat_order[CAT_ROWS_MAX];
static int cat_count;

static bool cat_header(int i) {
    return cat_order[i] >= CAT_FOLDER;
}

/* the pages: cat_order is a header then its items for each, a page lists one of them. cat_cur is the one showing */
#define CAT_PAGES_MAX 8
static int cat_from[CAT_PAGES_MAX], cat_rows[CAT_PAGES_MAX], cat_pages, cat_cur;

/* where row i of the open page sits in cat_order */
static int cat_at(int i) {
    return cat_order[cat_from[cat_cur] + i];
}

static const item_t *cat_item(int i) {
    return catalog[cat_at(i)];
}

/* case doesn't matter, symbols end up first */
static int cat_cmp(const char *a, const char *b) {
    for(; *a != '\0' && *b != '\0'; a++, b++) {
        char x = (char)(*a >= 'A' && *a <= 'Z' ? *a - 'A' + 'a' : *a);
        char y = (char)(*b >= 'A' && *b <= 'Z' ? *b - 'A' + 'a' : *b);

        if(x != y)
            return x - y;
    }
    return *a - *b;
}

static const char *cat_name(int page) {
    unsigned char h = cat_order[cat_from[page] - 1];

    return h == CAT_KEYS ? "Keys" : h == CAT_ALL ? "All" : folders[h - CAT_FOLDER].name;
}

static const char *cat_label(int i) { return cat_item(i)->label; }
static const char *cat_help(int i)  { return cat_item(i)->help; }

/* the key column, the shell knows the keys */
static const char *cat_keys(int i) {
    return host_item_keys((unsigned)cat_at(i));
}

static bool cat_pick(int i) {
    const item_t *it;

    it = cat_item(i);
    if(!pick(it, true)) {
        core.status = it->have == HAVE_NO ? "unsupported" : "keypad only";
        return true;
    }
    will_edit(false);
    pick(it, false);
    return true;
}

/* the soft keys are pages of their own: Keys gets no key, five's all there is. left and right go round all of them */
static const char *const cat_softkeys[5] = { "Algebra", "Calculus", "Functions", "Templates", "All" };

static char cat_title[24];
static page_t catalog_page; /* below */

/* page p on show, its name and place in the title, cursor on top */
static void cat_goto(int p) {
    int len;

    cat_cur = p;
    catalog_page.count = cat_rows[p];
    strncpy(cat_title, cat_name(p), 15);
    cat_title[15] = '\0';
    len = (int)strlen(cat_title);
    cat_title[len++] = ' ';
    len += int_text(cat_title + len, p + 1);
    cat_title[len++] = '/';
    int_text(cat_title + len, cat_pages);
    catalog_page.title = cat_title;
    page_reset();
}

/* the k-th soft key's page, Keys not counted */
static int cat_jump(int k) {
    int p, seen = 0;

    for(p = 0; p < cat_pages; p++) {
        if(cat_order[cat_from[p] - 1] == CAT_KEYS)
            continue;
        if(seen++ == k) {
            cat_goto(p);
            break;
        }
    }
    return -1;
}

static bool cat_turn(int dir) {
    cat_goto((cat_cur + dir + cat_pages) % cat_pages);
    return true;
}

/* shift / alpha right on a row opens its usage page */
static bool cat_more(int i) {
    const char *lines[12], *two[2];
    const item_t *it;
    int n;

    it = cat_item(i);
    n = usage_lines(it->word, lines, 12);
    if(n == 0 && it->help != NULL) { /* no page of its own, what the row says */
        two[0] = it->label;
        two[1] = it->help;
        return work_open_doc(two, 2) == NULL;
    }
    return n > 0 && work_open_doc(lines, n) == NULL;
}

static page_t catalog_page = {
    "Catalog", 0, cat_label, cat_keys, cat_help, cat_pick, NULL, cat_softkeys, cat_jump, NULL, cat_turn, cat_more
};

/* where an item sits in catalog[], folders only have the pointers */
static int cat_index(const item_t *it) {
    unsigned i;

    for(i = 0; i < catalog_count; i++)
        if(catalog[i] == it)
            return (int)i;
    return -1;
}

static bool folder_has(const folder_t *f, const item_t *it) {
    unsigned j;

    for(j = 0; j < f->count; j++)
        if(f->items[j] == it || (f->items[j]->kind == ITEM_FOLDER && folder_has(f->items[j]->sub, it)))
            return true;
    return false;
}

static bool in_a_folder(const item_t *it) {
    unsigned f;

    for(f = 0; f < FOLDER_COUNT; f++)
        if(folder_has(&folders[f], it))
            return true;
    return false;
}

/* a folder's items in menu order, subfolders opened up in place */
static void cat_add_folder(const folder_t *f) {
    unsigned j;

    for(j = 0; j < f->count && cat_count < (int)sizeof cat_order; j++) {
        int at;

        if(f->items[j]->kind == ITEM_FOLDER) {
            cat_add_folder(f->items[j]->sub);
            continue;
        }
        at = cat_index(f->items[j]);
        /* settings show no on/off here, they have tools and mode */
        if(at >= 0 && catalog[at]->kind != ITEM_SETTING)
            cat_order[cat_count++] = (unsigned char)at;
    }
}

/* a header then its items a-z, insertion sort is plenty for ~60. all of them
   for All, just the ones no folder has for Keys */
static void cat_sorted(unsigned char header, bool everything) {
    unsigned i;
    int from;

    if(cat_count < (int)sizeof cat_order)
        cat_order[cat_count++] = header;
    from = cat_count;
    for(i = 0; i < catalog_count && cat_count < (int)sizeof cat_order; i++) {
        int k = cat_count;

        /* settings go in a settings page */
        if(catalog[i]->kind == ITEM_SETTING || (!everything && in_a_folder(catalog[i])))
            continue;
        cat_count++;
        for(; k > from && cat_cmp(catalog[cat_order[k - 1]]->label, catalog[i]->label) > 0; k--)
            cat_order[k] = cat_order[k - 1];
        cat_order[k] = (unsigned char)i;
    }
}

void catalog_open(void) {
    /* built once. the folders keep their menu order, Keys and All go a-z */
    /* order? i hardly know 'er bwhahaHAHAah */
    if(cat_count == 0) {
        unsigned f;

        for(f = 0; f < FOLDER_COUNT; f++) {
            int head = cat_count;

            if(cat_count < (int)sizeof cat_order)
                cat_order[cat_count++] = (unsigned char)(CAT_FOLDER + f);
            cat_add_folder(&folders[f]);
            if(cat_count == head + 1)
                cat_count = head;   /* nothing left in it (tools), no lonely header */
        }

        cat_sorted(CAT_KEYS, false);
        cat_sorted(CAT_ALL, true);
        cat_pages = 0;
        for(f = 0; f < (unsigned)cat_count; f++) {
            if(cat_header((int)f)) {
                if(cat_pages == CAT_PAGES_MAX)
                    break;
                cat_from[cat_pages] = (int)f + 1;
                cat_rows[cat_pages++] = 0;
            } else if(cat_pages > 0) {
                cat_rows[cat_pages - 1]++;
            }
        }
    }
    cat_goto(cat_cur); /* the page it was on last time */
    page_open(&catalog_page);
}
