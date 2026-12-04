#ifndef FLUXION_CORE_WORK_H
#define FLUXION_CORE_WORK_H

/*
    the steps page without the drawing: which steps are open, the rows they make,
    the cursor line and what's folded. shell/work.c lays the rows out and draws them
*/

#include <stdbool.h>
#include "input/actions.h"
#include "engine/ast.h"
#include "engine/cas/steps.h"

#define WORK_ROWS_MAX (STEPS_MAX * 2) /* a line and a move each */

/* src is the line inside solve( ), it gets cut up. NULL when it opened, or what to say */
const char *work_open(char *src);
/* src is the line inside system( ). linear ones by elimination. NULL when it opened, or what to say */
const char *work_open_system(char *src);
/* tangent(, critical(, normal( and the like (a STEPS_ kind from steps.h): f, and the point a for a tangent, normal or taylor. n is a taylor's order. copies what it keeps */
const char *work_open_command(int kind, pcas_ast_t *f, pcas_ast_t *a, int n, Symbol var);
/* the steps for expand( or factor( on e (the page keeps it) */
const char *work_open_expr(char kind, pcas_ast_t *e); /* 'e' expand, 'f' factor, 's' simplify */
/* the steps for d/dx(...), a limit or an integral, e is that node and the page keeps it */
const char *work_open_calc(pcas_ast_t *e);
/* for a caller that works its own steps out (sum( and product(): fill what work_prepare gives, then open them. NULL when it opened, or what to say */
steps_t *work_prepare(void);
/* the one spare page for a command that builds its page out of another one's (an equation's steps, a limit's) before it goes onto the prepared one. ~2.3 KB of the CE's RAM, so every command shares it and nobody keeps their own */
steps_t *work_scratch(void);
const char *work_open_prepared(void);
/* a page of text lines instead of steps: each one typeset as math, a ! at the start of a line makes it blue. NULL when it opened */
const char *work_open_doc(const char *const *lines, int n);
bool work_is_open(void);
void work_close(void);

/* an action on the page, wide = some line is wider than the page (a cursor to pan it). false if it means nothing here */
bool work_key(action_t a, bool wide);
const char *const *work_softkeys(void); /* the five method names, NULL for steps that don't have them */
int work_method(void);
unsigned work_off(void); /* a bit per method that doesn't fit */

/* the rows to draw. a row is a line of the steps, the move after it, or a line of a text page (a blue one is a move) */
unsigned work_generation(void); /* changes whenever the rows do */
int work_rows(void);
bool work_row_move(int i);
int work_row_level(int i); /* 0 a main line, 1 working under the main line above it */
bool work_row_kids(int i); /* a main line with working under it */
bool work_row_folded(int i);
bool work_hidden(int i); /* tucked away under a folded line */
const step_t *work_row_step(int i); /* NULL on a text page */
int work_row_line(int i); /* its index in the steps */
const char *work_row_text(int i); /* text page only */
const steps_t *work_steps(void); /* until work_release, NULL on a text page */
Symbol work_var(void);
void work_release(void); /* the steps are boxes now, let go of them */
bool work_tree(void); /* some line has working, so the page has a cursor and folds */
int work_selected(void); /* the line the cursor's on */
void work_fold_all(bool on); /* every line with working folded or not */
void work_pick(int i); /* cursor to row i, flips its working */

#endif
