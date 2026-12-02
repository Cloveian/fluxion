#ifndef FLUXION_CORE_EDIT_H
#define FLUXION_CORE_EDIT_H

#include "input/actions.h"

typedef enum {
    CORE_DONE,  /* handled, carry on */
    CORE_QUIT,
    CORE_SHELL  /* the shell does it: menus, popups, keypad, mode page, pointer on the line */
} core_result_t;

/* a key (or click on the history) while no overlay is open */
core_result_t core_act(action_t a);

#endif
