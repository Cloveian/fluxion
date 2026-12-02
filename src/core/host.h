#ifndef FLUXION_CORE_HOST_H
#define FLUXION_CORE_HOST_H

#include <stdbool.h>
#include <stddef.h>
#include "editor/editor.h"
#include "core/answer.h"
#include "core/history.h"

/* what the core needs from the machine it runs on. defined once by whoever links the core (shell/host.c), the core includes no platform header */

/* a slot is a name up to 8 letters. writes the whole thing, false if it couldn't */
bool host_store_save(const char *slot, const void *data, size_t n);
/* up to max bytes, returns how many there were (0 = no such slot) */
size_t host_store_load(const char *slot, void *buf, size_t max);

/* the system clipboard as text. get returns a copy the caller frees, NULL when there's none */
void host_clipboard_put(const char *text);
char *host_clipboard_get(void);

/* the keys that type catalog item number catalog_index (an index into catalog[]), as text for the key column. NULL if none. valid until the next call */
const char *host_item_keys(unsigned catalog_index);

/* the layout's decimal flag for what's about to be laid out */
void host_decimal(bool on);
/* a long run is about to start, the shell shows its working hint and starts watching for the break key */
void host_busy_start(void);

/* lays the answer out in the shell, keeps what it draws for the next entry. *row is its editor row, NULL for a stacked one. false if it couldn't lay it out (out of memory) */
bool host_answer(const ans_t *a, ed_row_t **row);
/* e is in the history now. line is the editor it was run from, NULL for one loaded from the store */
void host_entry_added(const entry_t *e, const editor_t *line);
/* the entry with that id left the history */
void host_entry_gone(unsigned id);

#endif
