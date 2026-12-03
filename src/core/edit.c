#include "core/edit.h"
#include "core/core.h"
#include "core/host.h"
#include "core/history.h"
#include "core/run.h"
#include "core/pick.h"
#include "core/paste.h"
#include "core/catalog_page.h"
#include "core/vars.h"
#include "core/names.h"
#include "core/form.h"

#include <stdlib.h>
#include <string.h>

/* typed one after another these are one undo step */
static bool runs(int c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == ','
        || c == ED_NEG || c == ED_PLUS || c == ED_SUB || c == ED_TIMES || c == ED_DIVIDE || c == CH_THETA;
}

/* an operator first thing on an empty line works on the last answer, like the
   TI. not (-), that's starting a new number */
static void ans_first(void) {
    if(ed_is_empty(&core.ed) && last_answer() != NULL)
        type_text(&core.ed, "ans");
}

/* what a key does to the line */
static core_result_t edit_act(action_t a) {
    switch(a.op) {
    case A_CHAR: case A_SELECT_LEFT: case A_SELECT_RIGHT: case A_NEXT_FORM: case A_DECIMAL:
    case A_CUT: case A_COPY: case A_PASTE: case A_UNDO: case A_CLEAR_LINE: case A_ITEM: case A_TEXT: case A_SELECT_ALL: case A_POINT: case A_POINT_DRAG:
        break;  /* they do their own */
    case A_FUNC: case A_TEMPLATE: case A_POWER: case A_TYPE:
    case A_BACKSPACE: case A_DELETE: case A_CLEAR:
        will_edit(false);
        break;
    default:
        core.typing_run = false;     /* not an edit (enter saves its own step) */
        break;
    }

    switch(a.op) {
    case A_QUIT:   return CORE_QUIT;
    case A_CHAR:
        if(a.m != 0)
            a.n = ed_typed_char(&core.ed, (char)a.n); /* a text keyboard's - and what ends an exponent */
        will_edit(runs(a.n));
        if(a.n == ED_PLUS || a.n == ED_SUB || a.n == ED_TIMES || a.n == ED_DIVIDE)
            ans_first();
        if(a.n == ED_DIVIDE && (ed_has_selection(&core.ed) || a.m != 0))   /* fraction template, typed / on the desktop too */
            ed_insert(&core.ed, ED_FRAC, NULL);
        else
            type_action(&core.ed, a);     /* sto-> is value -> name, see names.c */
        break;
    case A_TEMPLATE:
        if(a.n == ED_POW)
            ans_first();
        type_action(&core.ed, a);
        break;
    case A_FUNC: case A_POWER: case A_TYPE:
        type_action(&core.ed, a);
        break;
    case A_TEXT:
        will_edit(false);
        if(!paste_plain(a.s, strlen(a.s)))
            core.status = "not math";
        break;
    case A_ITEM: {
        const item_t *it = names_builtin(a.s, (int)strlen(a.s));

        if(it != NULL && pick(it, true)) {
            will_edit(false);
            pick(it, false);
        }
        break;
    }

    /* with something selected, left/right just drop it on that side (like any
       text box) */
    case A_LEFT:
        if(ed_has_selection(&core.ed))
            ed_deselect(&core.ed, true);
        else
            ed_left(&core.ed);
        break;
    case A_RIGHT:
        if(ed_has_selection(&core.ed))
            ed_deselect(&core.ed, false);
        else
            ed_right(&core.ed);
        break;
    case A_UP:
        if(!ed_up(&core.ed))
            history_open();
        break;
    case A_DOWN:   ed_down(&core.ed); break;
    case A_SLOT:   ed_tab(&core.ed, a.n); break;
    case A_SELECT_LEFT:  core.typing_run = false; ed_select_left(&core.ed); break;
    case A_SELECT_RIGHT: core.typing_run = false; ed_select_right(&core.ed); break;
    case A_LINE_START:   ed_home(&core.ed); break;
    case A_LINE_END:     ed_end(&core.ed); break;

    case A_BACKSPACE: case A_CLEAR: ed_backspace(&core.ed); break;
    case A_DELETE: ed_delete(&core.ed); break;
    case A_CLEAR_LINE:
        /* on an empty line it clears the screen instead. nothing gets deleted,
           the history just scrolls up out of view and up brings it back */
        if(a.n && ed_is_empty(&core.ed)) {
            core.cleared = history_len;
            break;
        }
        will_edit(false);
        ed_clear(&core.ed);
        break;
    case A_CUT:
    case A_COPY: {
        ed_row_t *copy = ed_copy(&core.ed);

        if(copy == NULL) {
            core.status = ed_has_selection(&core.ed) ? "no memory" : "no selection";
            break;
        }
        ed_row_free(core.clipboard);
        core.clipboard = copy;
        clipboard_share(copy);
        if(a.op == A_CUT) {
            will_edit(false);
            ed_erase_selection(&core.ed);
        }
        break;
    }
    case A_PASTE: {
        char *raw = host_clipboard_get(), *outside = raw;
        bool theirs = raw != NULL && (core.shared == NULL || strcmp(raw, core.shared) != 0); /* copied somewhere else since */
        ed_row_t *row;

        if(theirs) {
            outside = paste_norm(raw);
            free(raw);
            raw = NULL;
        }
        row = theirs && outside != NULL ? row_from_text(outside) : NULL;
        if(theirs && row == NULL) {
            if(outside == NULL) {
                core.status = "paste: not math";
            } else if(!paste_command(outside)) {
                will_edit(false);
                if(!paste_plain(outside, strlen(outside)))
                    core.status = "paste: not math"; /* what went in before it stopped stays */
            }
        } else if(row == NULL && core.clipboard == NULL) {
            core.status = "no copy";
        } else {
            will_edit(false);
            ed_paste(&core.ed, row != NULL ? row : core.clipboard);
        }
        ed_row_free(row);
        free(outside);
        break;
    }
    case A_UNDO:
        core.typing_run = false;
        if(!ed_undo(&core.ed))
            core.status = "no undo";
        break;
    case A_SELECT_ALL:
        core.typing_run = false;
        ed_select_all(&core.ed);
        break;
    case A_POINT: case A_POINT_DRAG:
        core.typing_run = false;
        return CORE_SHELL;

    case A_ENTER:  evaluate(); break;
    case A_NEXT_FORM: form_set((form_t)((form_get() + 1) % FORM_COUNT)); break;
    case A_DECIMAL: decimal_once(); break;

    case A_SOFT: case A_MENU: case A_POPUP: case A_KEYPAD: case A_SETTINGS: case A_MENUBAR: case A_ZOOM: case A_FULLSCREEN: case A_PALETTE: case A_STEPS_VIEW:
        return CORE_SHELL;
    case A_CATALOG: catalog_open(); break;
    case A_VARS:   vars_open(); break;  /* the stored names, like the TI's vars */

    default:
        break;
    }
    return CORE_DONE;
}

core_result_t core_act(action_t a) {
    core_gen++;
    if(a.op == A_HIST_POINT) {
        int id = a.n / 2;
        bool want_out;

        if(id < 0 || id >= history_len)
            return CORE_DONE;
        want_out = a.n % 2 == 1 && history[id].out_row != NULL;
        if(core.hist == id && core.hist_out == want_out && !core.browsing && a.m == 0) {
            a.op = A_ENTER; /* the one that's lit goes in the line */
            history_act(a); /* always takes it */
            return CORE_DONE;
        }
        core.hist = id;
        core.hist_out = want_out;
        core.browsing = false;
        return CORE_DONE;
    }

    if(core.hist >= 0 && history_act(a))
        return CORE_DONE;
    return edit_act(a);
}
