#ifndef FLUXION_CORE_PICK_H
#define FLUXION_CORE_PICK_H

#include <stdbool.h>
#include "editor/editor.h"
#include "input/actions.h"
#include "core/catalog.h"

/* what picking a catalog item or typing a key does to an editor */

/* the Tools rows that do something, no [x] in front */
bool is_action(const item_t *it);
/* which simplifier bit a Tools setting maps to, 0 if it isnt one */
unsigned short setting(const item_t *it);
bool setting_on(const item_t *it);

void type_text(editor_t *e, const char *s);
/* the typing ones into e, false if a isn't typing */
bool type_action(editor_t *e, action_t a);

/* picks it into into, false if the editor can't do it yet. with dry set, only checks */
bool pick_into(editor_t *into, const item_t *it, bool dry);
/* the same into the input line */
bool pick(const item_t *it, bool dry);

#endif
