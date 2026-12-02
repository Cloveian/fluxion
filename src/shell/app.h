#ifndef FLUXION_APP_H
#define FLUXION_APP_H

#include <stdbool.h>
#include "engine/ast.h"
#include "core/answer.h"
#include "core/values.h"

/* the whole app - history, the input line, the soft-key folders. runs until
   [2nd][mode] (Esc / window closed on the PC). same code on both. */

void app_run(void);

void busy_start(void); /* the working hint and the break poll, for host_busy_start */
#endif
