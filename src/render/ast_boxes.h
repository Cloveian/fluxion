#ifndef FLUXION_AST_BOXES_H
#define FLUXION_AST_BOXES_H

/* engine tree -> boxes, the only part of render/ that knows the engine's nodes */

#include "layout.h"
#include "engine/ast.h"

/* builds and measures the boxes for e. returns NULL if out of memory. */
box_t *layout_build(pcas_ast_t *e, const layout_font_t *font);

/* a sum of body from k = lo up to hi, the sigma with the limits over and under it. NULL if out of memory */
box_t *layout_sum(pcas_ast_t *body, Symbol k, pcas_ast_t *lo, pcas_ast_t *hi, const layout_font_t *font);

/* [body] with hi over lo at the right bracket, the antiderivative of a definite integral before the ends go in. NULL if out of memory */
box_t *layout_evaluated(pcas_ast_t *body, pcas_ast_t *lo, pcas_ast_t *hi, const layout_font_t *font);

/* the decimal form: numbers that aren't whole (and a/b of two numbers) come out as
   1.25 / 0.333333 instead of fractions. stays on until it's turned off, gives back what it was */
bool layout_decimal(bool on);

#endif
