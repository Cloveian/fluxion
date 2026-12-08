#ifndef FLUXION_EDITOR_H
#define FLUXION_EDITOR_H

/*
    the input line: what's been typed so far, as a tree, plus the cursor.
    nspire style (docs/design-choices/input.md): mostly plain typing, templates
    for the 2D things (fraction, exponent, roots, |x|, functions).

    this file knows nothing about keys. the key handling in app.c calls these.

    a row is a list of items. an item is a character or a template; templates have
    slots, and each slot is a row. the cursor is a position in one row.
*/

#include <stdbool.h>
#include "render/layout.h"
#include "engine/ast.h"

typedef enum {
    ED_CHAR, /* one character */
    ED_FRAC, /* slot 0 top, slot 1 bottom */
    ED_POW, /* slot 0 is the exponent, base is whatever's right before it */
    ED_SQRT, /* just slot 0 */
    ED_NROOT, /* slot 0 index, slot 1 radicand */
    ED_PARENS, /* slot 0. ( around a selection and answers pasted back. typed ( and ) are plain characters */
    ED_ABS,
    ED_FUNC, /* name then slot 0, so sin, asin, ln, log, int ... */
    ED_LOGB, /* log_b(x), slot 0 the base and slot 1 the argument */
    ED_TMPL /* a template with up to 4 slots, name picks which (editor.c tmpls[]): integral, limit, sum, product, derivat */
} ed_kind_t;

/* characters, besides *dih*gits, a-z, . , ! = and layout.h's CH_PI / CH_THETA / CH_EULER / CH_IMAG / CH_INF */
#define ED_PLUS     '+'
#define ED_SUB      CH_MINUS  /* a subtract, spaced like + */
#define ED_NEG      '\x07'      /* negate, the (-) key. minus with no space after it */
#define ED_TIMES    '*'         /* shown as a dot */
#define ED_DIVIDE   '/'         /* typed inline (nspire), stacked once it's a result */
#define ED_SCI      '\x08'      /* the E in 2E3, [2nd][,]. drawn as a capital E, the engine gets [E] */

/* more special characters, past ED_NEG. font codes like layout.h's, see tools/bdf2c.py */
#define CH_LE       '\x10'
#define CH_GE       '\x11'
#define CH_NE       '\x12'
#define CH_DEG      '\x14'
#define CH_STO      CH_ARROW /* the sto-> arrow, expr -> name stores */
#define CH_PM       '\x16' /* +-, the steps page */
#define CH_DIV      '\x17' /* the *dih*vide sign, /3 done to both sides */
#define CH_TIMES    '\x18' /* the same for *2 */

typedef struct ed_row ed_row_t;
typedef struct ed_node ed_node_t;

/* undo keeps whole copies of the line, so not too many (they're ~1 KB each on a long line). the CE's heap is ~16 KB total */
#ifdef __TICE__
#define ED_UNDO_MAX 4
#else
#define ED_UNDO_MAX 16
#endif

typedef struct {
    ed_row_t *root, *row;
    int pos;
} ed_state_t;

typedef struct {
    ed_row_t *root;
    ed_row_t *row; /* row the cursor sits in */
    int pos; /* index of the item we're before (0 = start of row) */
    int anchor; /* other end of the selection, in the same row. -1 when nothing's selected */

    ed_state_t undo[ED_UNDO_MAX];
    int undo_len;
#ifdef ED_REDO /* pc build only (makefile), the calculators lack the RAM for another stack */
    ed_state_t redo[ED_UNDO_MAX];
    int redo_len;
#endif
} editor_t;

bool ed_init(editor_t *ed);
void ed_free(editor_t *ed);
void ed_clear(editor_t *ed); /* empties the line, keeps the undo steps */
bool ed_is_empty(const editor_t *ed);

/* typing. return false if out of memory or not allowed here. */
bool ed_insert_char(editor_t *ed, char c);              /* ')' with no ( open before it leaves the brackets it's in */
bool ed_insert(editor_t *ed, ed_kind_t kind, const char *name);  /* name: ED_FUNC and ED_TMPL only. ED_FRAC pulls the term before the cursor on top */

/* a pasted integral(f,x,a,b), limit(f,x,a), sum(f,k,a,b) or product(f,k,a,b) as the template, args in the call's order (copies are taken).
   false (and nothing inserted) when name isn't one of those or there are too many or few args */
bool ed_insert_call(editor_t *ed, const char *name, const ed_row_t *const *args, int n);

/* what a character typed on a text keyboard should mean here: a - at the start, after ( , = < > or another operator is a negate, and an operator or comma or ) typed in a finished exponent steps out of it first.
   returns the code to insert (c itself when nothing changes) */
char ed_typed_char(editor_t *ed, char c);

/* moving. these drop the selection. up/down return false if there was nowhere to go
   (the app goes into the history then) */
void ed_left(editor_t *ed);
void ed_right(editor_t *ed);
bool ed_tab(editor_t *ed, int dir); /* next (1) or previous (-1) box of the template the cursor is in, out of it past the ends. false when it's in none */
bool ed_up(editor_t *ed);
bool ed_down(editor_t *ed);
void ed_home(editor_t *ed);
void ed_end(editor_t *ed);

/*
    selecting, whole items at a time (never goes into a template). at the edge of a
    slot it grows to the whole template, like the nspire. typing or pasting replaces
    the selection; a template (brackets, fraction, root, function) goes around it.
*/
void ed_select_left(editor_t *ed);
void ed_select_right(editor_t *ed);
void ed_select_to(editor_t *ed, bool end); /* start or end of the row the cursor is in */
void ed_select_all(editor_t *ed); /* the whole row the cursor is in */
/* cursor to the spot nearest a click at (x, y) from the line's left edge and baseline. extend selects from where it was, same row only */
void ed_click(editor_t *ed, const layout_font_t *font, int x, int y, bool extend);
bool ed_has_selection(const editor_t *ed);
void ed_deselect(editor_t *ed, bool to_start); /* cursor goes to the start or the end of it */
void ed_erase_selection(editor_t *ed);

/* copies of rows, for the clipboard and the history. NULL if there's nothing or no memory */
ed_row_t *ed_copy(const editor_t *ed); /* the selection */
ed_row_t *ed_copy_line(const editor_t *ed);
ed_row_t *ed_row_copy(const ed_row_t *r);
bool ed_paste(editor_t *ed, const ed_row_t *clip);
void ed_row_free(ed_row_t *r);

/* an answer's boxes (layout_build) back into a row, for the history */
ed_row_t *ed_from_box(const box_t *b);
/* an engine tree laid out and turned into a row, e stays the caller's. NULL if out of memory */
ed_row_t *ed_from_tree(pcas_ast_t *e);

/* puts a copy of row in ed, for browsing the history (nobody edits it, promise) */
bool ed_load(editor_t *ed, const ed_row_t *row, bool at_end);

/* undo. the app saves a step before a key changes the line */
void ed_checkpoint(editor_t *ed);
bool ed_undo(editor_t *ed);
#ifdef ED_REDO
/* what the last undo took back, until the next edit */
bool ed_redo(editor_t *ed);
#endif

/*
    deleting, with rules that are always the same (MathPrint's aren't):
      backspace  deletes the character on the left. a template on the left: steps
                 into it. at the start of a template: removes it, but what was in
                 it stays (sin(x+1) -> x+1).
      delete     deletes what's on the right. a template keeps its insides the
                 same way.
*/
void ed_backspace(editor_t *ed);
void ed_delete(editor_t *ed);

/* the engine's string syntax (see catalog.c), or NULL if something's unfinished
   (an empty slot, nothing typed). caller frees. */
char *ed_to_engine(const editor_t *ed);

/* the same for any row (a stored value, the vars page) */
char *ed_row_to_engine(const ed_row_t *r);

/* why the last ed_to_engine() / ed_command_arg() gave NULL, for the status line.
   NULL means the usual, something's unfinished */
extern const char *ed_error;

/* a copy of items [from, to) of a row, for splitting a line at the sto arrow.
   ans in it becomes the answer itself, so whats stored doesn't move with it */
ed_row_t *ed_row_slice(const ed_row_t *r, int from, int to);

/*
    rows as bytes, for keeping the history and the stored names between runs
    (device/store.h). save returns how many bytes it wrote, 0 if it didn't fit
    or the row's too long for the format (255 items per row). load builds a fresh
    row from the first *used bytes, NULL if they're nonsense (an old appvar) or
    out of memory. the format is editor.c's business, bump ED_FORMAT when it changes
*/
#define ED_FORMAT 1
size_t ed_row_save(const ed_row_t *r, unsigned char *buf, size_t max);
ed_row_t *ed_row_load(const unsigned char *buf, size_t n, size_t *used);

/* where a character sits in a row (the arrow), -1 if it isn't there. _last for
   the comma before solve's variable */
int ed_row_find_char(const ed_row_t *r, char c);
int ed_row_find_last(const ed_row_t *r, char c);

/* the row inside the command when the line is one (see ed_command), else NULL */
const ed_row_t *ed_command_row(const editor_t *ed);

/* any of the commands typed out, if its brackets are the whole line, turned into
   the picked version. true if it did. app.c calls it right before running a line */
bool ed_fold_command(editor_t *ed);

/* the letters from item `from` to the end of the row, lowercased into buf (max + 1
   long). -1 if anything there isn't a letter or there are more than max */
int ed_row_word(const ed_row_t *r, int from, char *buf, int max);
/* the letters of a row that is exactly fn(letters), lowercased into arg, their count. -1 if it isn't one */
int ed_row_call(const ed_row_t *r, const char *fn, char *arg, int max);
/* name(letter)=body at the start of the row: the item the body starts at, name and the letter filled in (name up to max letters). -1 when the row isn't one, 0 length body counts */
int ed_row_definition(const ed_row_t *r, char *name, int max, char *param);
int ed_row_length(const ed_row_t *r);

/* does r use the stored row target, directly or through other names. it's how
   storing catches a loop before it hangs */
bool ed_row_reaches(const ed_row_t *r, const ed_row_t *target);

/*
    names. the app plugs a lookup in: given a run of letters (lowercased, n of
    them) it says how many the first name takes (0 = just a one-letter variable)
    and what it is. letters stay letters in the editor, this is only how a run gets
    read (put_row) and drawn (lay_row), so "redone on every edit" comes for free.
    a stored name's value goes to the engine in its place, in brackets, and gets
    drawn bold. from names.c
*/
typedef struct {
    int len;
    const char *engine; /* what the engine gets, "sin" or "pi". NULL when it's row */
    const ed_row_t *row; /* a stored value, put in its place (and read the same way, so it's live) */
    const char *shown; /* drawn instead of the letters (the pi glyph), NULL = the letters */
    bool bold;
    char param; /* a stored function: the letter of its parameter, row is its body. 0 for a value */
} ed_name_t;
extern bool (*ed_name_lookup)(const char *letters, int n, ed_name_t *out);

/* the last answer's row, NULL if there isn't one. the app plugs it in. while
   there is one, the letters "ans" read as it, bold, the same as a stored name */
extern const ed_row_t *(*ed_ans)(void);

/* when the whole line is a single command (expand, factor, eval, solve), its name. else NULL.
   the app runs those itself; the engine's parser doesn't know them. */
const char *ed_command(const editor_t *ed);

/* the list ed_command goes by, so there's one place to add a command. is name
   one, and does s (engine syntax) have one( anywhere in it */
bool ed_is_command(const char *name);
bool ed_has_command(const char *s);

/* the innermost command that sits inside the line (the sum in expand(sum(...)) or in 2 + sum(...)), its row and place in it. false for none. a line that is one command doesn't count as inside itself */
bool ed_inner_command(const editor_t *ed, ed_row_t **row, int *idx);
/* item idx of row as a row of its own, new */
ed_row_t *ed_item_row(const ed_row_t *row, int idx);
/* item idx gone and (with) in its place */
bool ed_item_replace(ed_row_t *row, int idx, const ed_row_t *with);

/* ...and what's inside the command, in engine syntax (NULL if unfinished). caller frees. */
char *ed_command_arg(const editor_t *ed);

/* the line is a command with nothing in its brackets */
bool ed_command_empty(const editor_t *ed);

/* boxes for drawing, measured with font. the cursor is drawn if cursor is true. */
box_t *ed_layout(const editor_t *ed, const layout_font_t *font, bool cursor);
box_t *ed_row_layout(const ed_row_t *row, const layout_font_t *font);

#endif
