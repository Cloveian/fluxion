#ifndef FLUXION_POLYFN_H
#define FLUXION_POLYFN_H

#include <stdbool.h>

/* fromroots(, inverse(, discriminant(, apart( and divide(. same as geom_run: true if cmd was one of these and the
   answer (or a message) is already pushed. src gets cut up at the commas */
bool polyfn_run(const char *cmd, char *src);

/* cmd is one of this family's commands that's built in */
bool polyfn_has(const char *cmd);

/* the steps page for divide( and apart(, same src. NULL when it opened, or what to say */
const char *polyfn_work(const char *cmd, char *src);

#endif
