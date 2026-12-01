#ifndef FLUXION_RANGE_H
#define FLUXION_RANGE_H

#include <stdbool.h>

/* range(f [,x]), the y values f takes. false for any other cmd, otherwise the
   answer or a message is on the history. src gets cut at its comma */
bool range_run(const char *cmd, char *src);

#endif
