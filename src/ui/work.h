#ifndef FLUXION_WORK_H
#define FLUXION_WORK_H

/*
    the steps page, show the work for a solve. the methods are the soft keys, and
    the app hands it its keys while it's open, like a page.
*/

#include <stdbool.h>
#include "input/actions.h"
#include "engine/ast.h"
#include "engine/cas/steps.h"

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
const char *work_open_prepared(void);
/* a page of text lines instead of steps: each one typesset as math, a ! at the start of a line makes it blue. NULL when it opened */
const char *work_open_doc(const char *const *lines, int n);
bool work_is_open(void);
void work_close(void);
bool work_act(action_t a); /* false if it means nothing here */
const char *const *work_softkeys(void); /* the five method names, NULL for steps that don't have them */
/* everything under the status bar */
void work_draw(void);

#endif
