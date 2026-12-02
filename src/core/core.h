#ifndef FLUXION_CORE_CORE_H
#define FLUXION_CORE_CORE_H

#include <stdbool.h>
#include "editor/editor.h"
#include "core/answer.h"

/* what the brain keeps between keys, one global. the shell reads it and the history code works on it */

typedef struct {
    editor_t ed;
    editor_t view;      /* scratch, and the one that's browsed into when an entry is highlighted */
    editor_t *running;  /* the editor whose line is being run, for the push. the form keys run from view */
    const char *status; /* one-line message above the input, or NULL */
    bool typing_run;    /* the last key typed a plain character. a run of those is one undo step */
    int menu_from;      /* the answer highlighted when a menu opened, for show steps */

    int hist;           /* entry highlighted, -1 = typing in the input line */
    int cleared;        /* [on][clear] on an empty line scrolls everything below this up out of view */
    bool hist_out;      /* its answer instead of its input */
    bool browsing;      /* moving around inside it, with view */

    ed_row_t *clipboard;
    char *shared;       /* last copy as the system clipboard has it, pasting the same keeps the editor's rows */
} core_state_t;

extern core_state_t core;

/* false if the input line couldn't be made. loads the history and the names, shutdown saves them */
bool core_init(void);
void core_shutdown(void);

/* counts every key the core was given, core_changed says if there was one since it was last asked */
extern unsigned core_gen;
bool core_changed(void);

/* call before a key changes the line */
void will_edit(bool typing);
/* the line's been run, clear it (undo brings it back) */
void line_done(void);

/* the answer model laid out by the shell and pushed on the history. frees a */
void push_ans(ans_t *a, const char *message, unsigned long ms);
/* an entry with just a message */
void push_message(const char *message, unsigned long ms);

#endif
