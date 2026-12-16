#ifndef FLUXION_NAMES_H
#define FLUXION_NAMES_H

/*
    names: what a run of typed letters can mean. the built-in words come from the
    catalog (sin, pi, solve, ...) and the stored ones from [sto->]. a run like
    "sinh" gets cut into the longest names from the left, on every edit, so the
    letters stay letters in the editor and this is just how they're read and
    drawn. bold = it has a value (e, i, anything stored), plain = a variable.
    design in docs/design-choices/input.md, Names.
*/

#include "editor/editor.h"
#include "core/catalog.h"

#define NAMES_MAX 32 /* stored at once. its RAM, not forever */
#define NAME_LEN  8 /* letters, same as a TI variable (and an appvar, later) */

/* plug the editor's lookup in and bring back whats saved. call once at startup */
void names_init(void);

/* to the store (device/store.h). the app calls it after a store or delete and
   on the way out. false if it didn't fit or couldn't be written */
#define NAMES_SAVE_MAX 4096
bool names_save(void);
extern unsigned names_version; /* counts the saves, a stored value could have changed since */

/* the stored ones */
int names_count(void);
const char *names_name(int i);
const ed_row_t *names_row(int i);
int names_find(const char *name, int n); /* -1 if there's no such name */
bool names_delete(int i);

/* the catalog item that's exactly this word, NULL if none */
const item_t *names_builtin(const char *word, int n);

/* a whole input line with a sto arrow in it: whats left of the arrow gets stored
   under the letters right of it, nothing left of it deletes the name. NULL if it
   went fine, else the message to show. *deleted says which happened */
const char *names_store_line(const ed_row_t *line, int arrow, bool *deleted);

/* a line that is name(letter)=body defines a function: stored under the name, the body read live like a stored value. *handled says the line had that shape. NULL when it went fine, else the message to show */
const char *names_define_line(const ed_row_t *line, bool *handled);

/* var(rate) declares a name of 2-8 letters as one variable (plain, no value), [sto->] rate on its own undoes it. same return as the two above */
const char *names_declare_line(const ed_row_t *line, bool *handled);
int names_declared_count(void);
/* what a command's "shown" variable char says: 1-8 is a declared name, else the char itself (put in buf, 2 bytes) */
const char *names_shown(char shown, char *buf);
const char *names_declared(int i);

/* does this one-letter variable have a value, for "x is stored" in solve */
bool names_is_stored_letter(char c);

#endif
