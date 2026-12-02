#ifndef FLUXION_CORE_RUN_H
#define FLUXION_CORE_RUN_H

#include <stdbool.h>
#include "editor/editor.h"
#include "core/form.h"

/* the command runner: what Enter does with a line, and the steps and form keys that redo an answer */

/* parse what's in line, run the command or a simplify, push the answer. true if something got pushed (the caller clears the line then) */
bool run_line(editor_t *line);
/* Enter on the input line */
void evaluate(void);
/* the steps page for the highlighted (or last) answer */
void show_steps(void);
/* switch form and redo the last answer in it */
void form_set(form_t f);
/* [alpha][enter], the last answer as a decimal just this once */
void decimal_once(void);

const char *form_label(void); /* "by hand", "expanded", ... */
void form_next(void); /* cycles the form and redoes the last answer, like [2nd][enter] */

#endif
