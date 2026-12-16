#ifndef FLUXION_COMMANDS_H
#define FLUXION_COMMANDS_H

#include <stdbool.h>

/* app commands by name, false when cmd isn't one (or the build left it out). otherwise the answer or a message is on the history and src got cut up at its commas */
bool commands_run(const char *cmd, char *src);

#endif
