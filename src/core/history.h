#ifndef FLUXION_CORE_HISTORY_H
#define FLUXION_CORE_HISTORY_H

#include <stdbool.h>
#include "editor/editor.h"
#include "input/actions.h"

/*
    the history works like the nspire's. up from the line highlights the last answer, up
    again its input, up again the answer before... enter pastes it, [on]+2
    copies it. left/right goes inside it (browsing) to select just a part.
*/

/* the CE's heap is ~16 KB and every entry is its rows. -DHISTORY_LEAN on the PC tries that out */
#if defined(__TICE__) && !defined(HISTORY_LEAN)
#define HISTORY_LEAN 1
#endif

/* old ones just scroll off the top */
#ifdef HISTORY_LEAN
#define HISTORY_MAX 6
#else
#define HISTORY_MAX 16
#endif

typedef struct {
    ed_row_t *row, *out_row;    /* the line that was run and its answer, as editor rows. out_row NULL for a message or a stacked answer */
    const char *message;
    unsigned long ms;
    unsigned id;                /* never the same for two entries, the shell hangs what it drew off it */
    unsigned long key;          /* hash of the call and what it depends on (history_key), 0 for none */
} entry_t;

extern entry_t history[HISTORY_MAX];
extern int history_len;

/* a new entry for the line core.running has, takes the rows. the oldest goes when it's full */
void history_add(ed_row_t *row, ed_row_t *out_row, const char *message, unsigned long ms);
/* what entries added from now on are keyed by, run.c sets it to the call's hash and back to 0 */
extern unsigned long history_key;
/* an entry with that key and an answer row is already there: the same answer goes in again, not worked out twice. false when there isn't one */
bool history_again(unsigned long key);
/* while on, the next entry isnt added, its answer row is held for history_captured (an inner command's answer going into the outer one) */
void history_capture(bool on);
/* the held answer row (caller frees, NULL for a message or a stacked answer) and its message */
ed_row_t *history_captured(const char **message);
/* so a form switch swaps the last answer out instead of stacking a second copy */
void history_pop(void);
void history_clear(void);

/* the history between runs, through the host's store */
void history_save(void);
void history_load(void);

/* ans, for the editor. the newest answer there is, an error or a "stored" doesn't wipe it */
const ed_row_t *last_answer(void);

/* up off the top of the input line */
void history_open(void);
/* keys while the history's highlighted. true if the key was used up, else it goes back to the input line */
bool history_act(action_t a);

#endif
