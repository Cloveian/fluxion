#ifndef FLUXION_CORE_HOST_H
#define FLUXION_CORE_HOST_H

#include <stdbool.h>
#include <stddef.h>

/* what the core needs from the machine it runs on. defined once by whoever links the core (ui/host.c), the core includes no platform header */

/* a slot is a name up to 8 letters. writes the whole thing, false if it couldn't */
bool host_store_save(const char *slot, const void *data, size_t n);
/* up to max bytes, returns how many there were (0 = no such slot) */
size_t host_store_load(const char *slot, void *buf, size_t max);

/* the system clipboard as text. get returns a copy the caller frees, NULL when there's none */
void host_clipboard_put(const char *text);
char *host_clipboard_get(void);

#endif
