#ifndef FLUXION_SERIES_H
#define FLUXION_SERIES_H

#include <stdbool.h>

/* sum( and product(, true if cmd was one of them and the answer (or a message) is already pushed. src gets cut up at the commas */
bool series_run(const char *cmd, char *src);
/* cmd is sum, product or radius */
bool series_has(const char *cmd);
/* the steps page for sum(, product( or radius( src. NULL when it opened, or what to say */
const char *series_work(const char *cmd, char *src);

#endif
