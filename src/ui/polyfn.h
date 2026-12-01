#ifndef FLUXION_POLYFN_H
#define FLUXION_POLYFN_H

#include <stdbool.h>
#include "render/layout.h"

/* fromroots(, inverse(, apart( and divide(. same as geom_run: true if cmd was one of these and the
   answer (or a message) is already pushed. src gets cut up at the commas */
bool polyfn_run(const char *cmd, char *src, box_t *in);

/* the steps page for divide( and apart(, same src. NULL when it opened, or what to say */
const char *polyfn_work(const char *cmd, char *src);

#endif
