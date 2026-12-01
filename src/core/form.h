#ifndef FLUXION_CORE_FORM_H
#define FLUXION_CORE_FORM_H

/* the answer form and the simplifier toggles from the Tools menu, and the form put on top of a simplify */

#include <stdbool.h>
#include "engine/ast.h"
#include "engine/cas/cas.h"

#define SIMP_BASIC (SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL)

typedef enum { FORM_HAND, FORM_EXPANDED, FORM_FACTORED, FORM_DECIMAL, FORM_COUNT } form_t;

form_t form_get(void);
void form_put(form_t f); /* quiet, redoing the last answer is the app's */
const char *form_name(form_t f); /* NULL for by hand */
unsigned char form_canon(void); /* CANONICAL_ flags for simplify_canonical_form */
bool form_rationalize(void);
void form_toggle_rationalize(void);
unsigned short form_simp(void); /* SIMP_ flags the user left on */
void form_simp_toggle(unsigned short bit);
void form_apply(pcas_ast_t *e);

#endif
