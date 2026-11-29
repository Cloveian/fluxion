#ifndef FLUXION_APPLIED_H
#define FLUXION_APPLIED_H

#include <stdbool.h>
#include "render/layout.h"

/* average( area( mvt( continuous( and volume(, a first course's uses of the integral, the *dih*rivative and the limit. true
   if cmd was one of these, and then the answer (or a message) is already pushed. src is cut up at the commas */
bool applied_run(const char *cmd, char *src, box_t *in);
/* the steps page for these, only the ones that end in an integral have one. NULL when it opened, or what to say */
const char *applied_work(const char *cmd, char *src);
/* cmd is one of the commands above */
bool applied_has(const char *cmd);

#endif
