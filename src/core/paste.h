#ifndef FLUXION_CORE_PASTE_H
#define FLUXION_CORE_PASTE_H

#include <stdbool.h>
#include <stddef.h>
#include "editor/editor.h"

/* text from other programs into the line, and the line out to them */

/* system clipboard text as a row, NULL when it isn't math */
ed_row_t *row_from_text(const char *text);
/* "expand((x+1)^9)" from another program typed in as a comand. false and nothing typed if it isn't one */
bool paste_command(const char *text);
/* text from another program as plain math, a new string, NULL when it isn't */
char *paste_norm(const char *text);
/* the text typed in as it is. false when it has something an editor row can't hold */
bool paste_plain(const char *s, size_t n);
/* copied row out to other programs, as plain text */
void clipboard_share(const ed_row_t *row);

#endif
