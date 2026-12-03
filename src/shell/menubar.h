#ifndef FLUXION_MENUBAR_H
#define FLUXION_MENUBAR_H

#include <stdbool.h>
#include "input/actions.h"
#include "device/screen.h"

/* the desktop's menu bar: File Edit View, the five folders, Help. the folders drop down through menu.c, the other four are short action lists here */

#define BAR_HEADERS 9
enum { BAR_FILE, BAR_EDIT, BAR_VIEW, BAR_FOLDER0, BAR_HELP = BAR_FOLDER0 + 5 };

#ifdef SCREEN_RESIZABLE
/* a File / Edit / View / Help dropdown is open (the folders' are menu.c's) */
bool menubar_is_open(void);
/* a header's dropdown, closing whatever else was open. -1 is the first */
void menubar_open(int header);
/* the same, or shut when that one's already open. nothing while a page is up */
void menubar_toggle(int header);
void menubar_close(void);
/* the right click's dropdown at x y, on_history for the one over a history entry */
void menubar_context(int x, int y, bool on_history);
/* a key in an open dropdown, true when it picked something and run is what it does (closed already) */
bool menubar_act(action_t a, action_t *run);
/* a click on a header or in a dropdown. a is the action for it, A_NONE when it only closed one */
bool menubar_click(int x, int y, action_t *a);
/* the mouse moved over another header while a menu is open, so that one opens. true when it did */
bool menubar_hover(int x, int y);
/* left edge of a header, for the folder menus to hang from */
int menubar_x(int header);
/* the entries of File Edit View Help as one list, for the palette. false for a line between groups. keys is its shortcut text, "" for none */
int menubar_entry_count(void);
bool menubar_entry(int i, char *label, int n, action_t *a, char *keys, int kn);
void menubar_draw(void);
void menubar_draw_menu(void);
#else
static inline bool menubar_is_open(void) { return false; }
static inline void menubar_open(int header) { (void)header; }
static inline void menubar_toggle(int header) { (void)header; }
static inline void menubar_close(void) {}
static inline void menubar_context(int x, int y, bool on_history) { (void)x; (void)y; (void)on_history; }
static inline bool menubar_act(action_t a, action_t *run) { (void)a; (void)run; return false; }
static inline bool menubar_click(int x, int y, action_t *a) { (void)x; (void)y; (void)a; return false; }
static inline bool menubar_hover(int x, int y) { (void)x; (void)y; return false; }
static inline int menubar_x(int header) { (void)header; return 0; }
static inline void menubar_draw(void) {}
static inline void menubar_draw_menu(void) {}
#endif

#endif
