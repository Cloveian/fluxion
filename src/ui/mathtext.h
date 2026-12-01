#ifndef FLUXION_MATHTEXT_H
#define FLUXION_MATHTEXT_H

#include <stddef.h>
#include "render/layout.h"

/* plain text formula as boxes, layout_finish it. a^b raised, a/b of two operands a fraction, (..) grows, int pi inf <= >= -> != real signs */
/* NULL when out of memory */
box_t *mathtext(const char *s);

/* s into out with <= >= != -> and the words pi and inf as their signs, for text that's drawn as a plain string */
void mathtext_glyphs(char *out, size_t size, const char *s);

#endif
