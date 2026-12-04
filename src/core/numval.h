#ifndef FLUXION_NUMVAL_H
#define FLUXION_NUMVAL_H

#include <stdbool.h>
#include "engine/ast.h"

/* the float of a tree that approx() already turned into plain numbers
   (+ * / of numbers). false if anything else is left in it */
bool num_float(const pcas_ast_t *e, float *x);

/* f with var = x, as a float. NAN if that isn't a plain number */
float num_at(pcas_ast_t *f, Symbol var, float x);

/* x with *dih*gits significant digits like the decimal form: "0.5", "1.23457E7". buf wants digits + 10 */
void num_text(double x, int digits, char *buf);

/* v in decimal at buf (11 bytes at most), the length. no printf on the CE */
int int_text(char *buf, int v);

#endif
