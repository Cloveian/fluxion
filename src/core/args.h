#ifndef FLUXION_ARGS_H
#define FLUXION_ARGS_H

#include <stdbool.h>
#include "engine/ast.h"
#include "engine/error.h"

#define ARGS_LIMIT 17 /* max args_read can take. piecewise( with 8 pieces and its x=v, the most of any command */

/* cut src at the top level commas, in place. empty pieces kept (triangle(3,4,5,,,)
   needs them). how many pieces, 0 for more than max (src half cut up by then) */
int args_split(char *src, char **piece, int max);

/* NULL and err set on a parse error, an empty piece counts as one */
pcas_ast_t *args_parse(const char *s, pcas_error_t *err);

/* args_parse with degrees going in like the main line does it, so sin(30) < x means what it says */
pcas_ast_t *args_parse_deg(const char *s, pcas_error_t *err);

/* split + parse every piece. -1 on a parse error, nothing left allocated */
int args_read(char *src, pcas_ast_t **args, int max, pcas_error_t *err);

/* the other ways to write a command's pieces, in place on the pieces args_split made (not piece 0, that's the function).
   a <= x <= b (or < > >=) becomes a, b and x = a becomes a (points = false leaves those alone, volume's y=c is one).
   the letter goes at var_at, -1 for the end. new count, -1 with why set to what's wrong when it doesn't fit in room or the letters *dih*sagree */
int args_forms(char **piece, int n, int room, int var_at, bool points, const char **why);

/* (1, 2) as one piece becomes 1 and 2, for the commands that take points: slope((1, 2), (4, 8)). new count, -1 if it doesn't fit in room */
int args_tuples(char **piece, int n, int room);

/* args_read with the forms of args_forms. -1 on a parse error (err set, why NULL) or a bad form (why set), nothing left allocated */
#define FORM_POINTS 1 /* x = a */
#define FORM_TUPLES 2 /* (1, 2) */
int args_read_forms(char *src, pcas_ast_t **args, int max, int var_at, int flags, const char **why, pcas_error_t *err);

/* src with integral( and limit( written the other ways, integral(f, a <= x <= b) and limit(f, x = a),
   as their positional form. a new string to free, NULL when nothing changed (or out of memory) */
char *args_calls(const char *src);

/* one letter or theta. shown gets what the answer prints for it, NULL if not needed */
bool args_var(const char *s, Symbol *var, char *shown);

/* the solve( line as its two sides and the variable (work.c too). NULL when it read, or what to say */
const char *read_equation(char *src, pcas_ast_t **lhs, pcas_ast_t **rhs, Symbol *var, char *shown, char *rel);
/* system(...) cut into its equations (each lhs - rhs) and letters. what's wrong with it, or NULL */
const char *read_system(char *src, pcas_ast_t **eqs, Symbol *vars, char *shown, int *count);

/* f and the variable out of "f, x" (asym, domain, range). NULL with *why set when it can't */
pcas_ast_t *read_f(char *src, const char *usage, Symbol *var, char *shown, const char **why);

#endif
