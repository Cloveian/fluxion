#ifndef FLUXION_CONIC_H
#define FLUXION_CONIC_H

#include <stdbool.h>

/* ellipse( hyperbola(, both ways round. true if cmd was one of these, and then
   the answer (or a message) is already pushed, like geom_run. src is the
   argument the editor made and it gets cut up */
bool conic_run(const char *cmd, char *src);

#endif
