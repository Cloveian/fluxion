#include "core/host.h"
#include "core/catalog.h"
#include "core/names.h"
#include "core/pick.h"
#include "input/input.h"

#include <stdlib.h>
#include <string.h>

/* the key column. which row of the keypad's table types what picking the item
   would, both typed on a scratch line and compared. found on the first ask,
   a byte per item */
#define NO_KEY     255
#define LINE_BYTES 48
static unsigned char cat_key[256];

static size_t line_bytes(const editor_t *e, unsigned char *buf) {
    ed_row_t *r = ed_copy_line(e);
    size_t n = r != NULL ? ed_row_save(r, buf, LINE_BYTES) : 0;

    ed_row_free(r);
    return n;
}

static void cat_find_keys(void) {
    unsigned count = input_binding_count();
    struct { size_t n; unsigned char b[LINE_BYTES]; } *typed = malloc(count * sizeof *typed); /* ~5 KB, just while it looks */
    unsigned char want[LINE_BYTES];
    editor_t s;
    unsigned k, b;
    size_t n;
    bool plain;

    memset(cat_key, NO_KEY, sizeof cat_key);
    if(typed == NULL || !ed_init(&s)) {
        free(typed);
        return;
    }
    /* both sides start inside a ( so a ) has something to close */
    for(b = 0; b < count; b++) {
        ed_clear(&s);
        ed_insert_char(&s, '(');
        typed[b].n = type_action(&s, input_binding(b, &plain)) ? line_bytes(&s, typed[b].b) : 0;
    }

    for(k = 0; k < catalog_count && k < sizeof cat_key; k++) {
        const item_t *it = catalog[k];
        bool simplify = strcmp(it->label, "simplify") == 0;     /* that one's enter */

        if(it->kind == ITEM_SETTING || it->kind == ITEM_FOLDER)
            continue;
        ed_clear(&s);
        ed_insert_char(&s, '(');
        n = pick_into(&s, it, false) ? line_bytes(&s, want) : 0;
        for(b = 0; b < count && b < NO_KEY; b++) {
            action_t a = input_binding(b, &plain);

            if((a.op == A_ITEM && names_builtin(a.s, (int)strlen(a.s)) == it)
               || (simplify && a.op == A_ENTER && plain)
               || (n > 0 && typed[b].n == n && memcmp(typed[b].b, want, n) == 0)) {
                cat_key[k] = (unsigned char)b;
                break;
            }
        }
    }
    ed_free(&s);
    free(typed);
}

const char *host_item_keys(unsigned catalog_index) {
    static char text[24];
    static bool found;
    const char *engine;
    unsigned b;

    if(catalog_index >= catalog_count)
        return NULL;
    if(!found) {
        cat_find_keys();
        found = true;
    }
    engine = catalog[catalog_index]->engine;
    if(engine != NULL && strcmp(engine, "0-9") == 0)
        return input_digit_keys();
    if(engine != NULL && strcmp(engine, "A-Z") == 0)
        return input_letter_keys();
    if(catalog_index >= sizeof cat_key || (b = cat_key[catalog_index]) == NO_KEY)
        return NULL;
    return input_binding_text(b, text, sizeof text) ? text : NULL;
}
