#ifndef FLUXION_APP_H
#define FLUXION_APP_H

#include <stdbool.h>
#include "render/layout.h"
#include "engine/ast.h"
#include "core/answer.h"

/* the whole app - history, the input line, the soft-key folders. runs until
   [2nd][mode] (Esc / window closed on the PC). same code on both. */

void app_run(void);

/* for the mode page (ui/mode.c) */
const char *app_form_name(void); /* "by hand", "expanded", ... */
void app_next_form(void); /* cycles it and redoes the last answer, like [2nd][enter] */
bool app_rationalize(void);
void app_toggle_rationalize(void);
int app_form_index(void); /* for saving. set is quiet, no redoing the last answer */
void app_set_form_index(int i);

/* for the commands that live in their own file (ui/geom.c), so their answers
   come out the same as solve's. push takes in and out */
void push(box_t *in, box_t *out, const char *message, unsigned long ms);
void push_ans(box_t *in, ans_t *a, const char *message, unsigned long ms); /* takes a */
ans_t *value_ans(pcas_ast_t *v);
ans_t *values_ans(pcas_ast_t **v, int n);
ans_t *solutions_ans(char var, pcas_ast_t **roots, int n);
ans_t *point_ans(pcas_ast_t *x, pcas_ast_t *y);
box_t *value_box(pcas_ast_t *v);
box_t *values_box(pcas_ast_t **v, int n);
box_t *solutions_box(char var, pcas_ast_t **roots, int n);
box_t *point_box(pcas_ast_t *x, pcas_ast_t *y);
box_t *labelled(const char *label, box_t *values);
ans_t *labelled_ans(const char *label, ans_t *values);
/* f and the variable out of "f, x" (asym, domain, range). NULL when it already pushed the error */
pcas_ast_t *read_f(char *src, box_t *in, const char *usage, Symbol *var, char *shown);
/* the solve( line as its two sides and the variable (ui/work.c too). NULL when it read, or what to say */
const char *read_equation(char *src, pcas_ast_t **lhs, pcas_ast_t **rhs, Symbol *var, char *shown, char *rel);
/* system(...) cut into its equations (each lhs - rhs) and letters. what's wrong with it, or NULL */
const char *read_system(char *src, pcas_ast_t **eqs, Symbol *vars, char *shown, int *count);
#endif
