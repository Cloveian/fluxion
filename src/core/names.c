#include "core/names.h"
#include "core/catalog.h"
#include "core/host.h"

#include <stdlib.h>
#include <string.h>

/* the special characters a word is drawn as */
static const char SHOW_PI[] = {CH_PI, '\0'}, SHOW_INF[] = {CH_INF, '\0'};
static const char SHOW_THETA[] = {CH_THETA, '\0'};
static const char SHOW_E[] = {CH_EULER, '\0'};
static const char SHOW_I[] = {CH_IMAG, '\0'};

typedef struct {
  char name[NAME_LEN + 1];
  ed_row_t *row;
  char param; /* a function: the letter it takes, row is its body */
} var_t;

static var_t vars[NAMES_MAX];
static int count;

int names_count(void) { return count; }

const char *names_name(int i) { return vars[i].name; }

const ed_row_t *names_row(int i) { return vars[i].row; }

int names_find(const char *name, int n) {
  int i;

  for (i = 0; i < count; i++)
    if ((int)strlen(vars[i].name) == n &&
        strncmp(vars[i].name, name, (size_t)n) == 0)
      return i;
  return -1;
}

bool names_delete(int i) {
  if (i < 0 || i >= count)
    return false;
  ed_row_free(vars[i].row);
  memmove(&vars[i], &vars[i + 1], (size_t)(count - i - 1) * sizeof(var_t));
  count--;
  return true;
}

bool names_is_stored_letter(char c) {
  if (c >= 'A' && c <= 'Z')
    c = (char)(c - 'A' + 'a');
  return names_find(&c, 1) >= 0;
}

/* the longest built-in word that starts the run, NULL if none */
static const item_t *builtin(const char *s, int n, int *len) {
  const item_t *best = NULL;
  unsigned k;

  *len = 0;
  for (k = 0; k < catalog_count; k++) {
    const item_t *it = catalog[k];
    int wl = it->word != NULL ? (int)strlen(it->word) : 0;

    if (wl > *len && wl <= n && strncmp(it->word, s, (size_t)wl) == 0) {
      best = it;
      *len = wl;
    }
  }
  return best;
}

const item_t *names_builtin(const char *word, int n) {
  int len;
  const item_t *it = builtin(word, n, &len);

  return len == n ? it : NULL;
}

/* same for the stored ones, -1 if none */
static int stored(const char *s, int n, int *len) {
  int i, best = -1;

  *len = 0;
  for (i = 0; i < count; i++) {
    int wl = (int)strlen(vars[i].name);

    if (wl > *len && wl <= n && strncmp(vars[i].name, s, (size_t)wl) == 0) {
      best = i;
      *len = wl;
    }
  }
  return best;
}

/* declared variables, var(rate). plain names, no value. lowercase here, the
   engine's table has them as capitals, which is also what the editor sends it */
static char declared[SYM_NAMES_MAX][NAME_LEN + 1];
static char declared_up[SYM_NAMES_MAX][NAME_LEN + 1];
static int declared_count;

int names_declared_count(void) { return declared_count; }

const char *names_declared(int i) { return declared[i]; }

const char *names_shown(char shown, char *buf) {
  if (shown >= 1 && shown <= declared_count)
    return declared[shown - 1];
  buf[0] = shown;
  buf[1] = '\0';
  return buf;
}

static int declared_find(const char *s, int n) {
  int i;

  for (i = 0; i < declared_count; i++)
    if ((int)strlen(declared[i]) == n && strncmp(declared[i], s, (size_t)n) == 0)
      return i;
  return -1;
}

/* the longest declared one that starts the run, -1 if none */
static int declared_start(const char *s, int n, int *len) {
  int i, best = -1;

  *len = 0;
  for (i = 0; i < declared_count; i++) {
    int wl = (int)strlen(declared[i]);

    if (wl > *len && wl <= n && strncmp(declared[i], s, (size_t)wl) == 0) {
      best = i;
      *len = wl;
    }
  }
  return best;
}

static void upcase_declared(int k, const char *name, int n) {
  int i;

  for (i = 0; i < n; i++)
    declared_up[k][i] = (char)(name[i] - 'a' + 'A');
  declared_up[k][n] = '\0';
}

/* into the engine's table as well. false if that's full */
static bool declare_name(const char *name, int n) {
  int k = declared_count;

  upcase_declared(k, name, n);
  if (sym_declare(declared_up[k]) == SYM_INVALID)
    return false;
  memcpy(declared[k], name, (size_t)n);
  declared[k][n] = '\0';
  declared_count++;
  return true;
}

static void undeclare(int i) {
  int k;

  for (k = i; k < declared_count - 1; k++) {
    strcpy(declared[k], declared[k + 1]);
  }
  declared_count--;
  /* the engine's slots are handed out in oder, so it's redone from what's left */
  sym_forget_names();
  for (k = 0; k < declared_count; k++) {
    upcase_declared(k, declared[k], (int)strlen(declared[k]));
    sym_declare(declared_up[k]);
  }
}

/* the editor's hook. a stored name can't be a built-in word (storing one is
   refused) so whichever is longer wins, no ties */
static bool lookup(const char *s, int n, ed_name_t *out) {
  int bl, sl, dl;
  const item_t *it = builtin(s, n, &bl);
  int st = stored(s, n, &sl);
  int dc = declared_start(s, n, &dl);

  memset(out, 0, sizeof *out);
  if (dc >= 0 && dl > sl && dl > bl) { /* a plain name, the engine reads it as one variable */
    out->len = dl;
    out->engine = declared_up[dc];
    return true;
  }
  if (st >= 0 && sl >= bl) {
    out->len = sl;
    out->row = vars[st].row;
    out->param = vars[st].param;
    out->bold = true;
    return true;
  }
  if (it != NULL && strcmp(it->word, "inf") == 0 && n > bl)
    it = builtin(s, bl - 1, &bl); /* info, reinforce: the letters of a word, not the sign */
  if (it == NULL)
    return false;

  out->len = bl;
  out->engine = it->word;
  if (strcmp(it->word, "pi") == 0)
    out->shown = SHOW_PI;
  else if (strcmp(it->word, "inf") == 0)
    out->shown = SHOW_INF;
  else if (strcmp(it->word, "theta") == 0)
    out->shown = SHOW_THETA;
  else if (strcmp(it->word, "e") == 0)
    out->shown =
        SHOW_E; /* that glyph's already bold, thats the whole point of it */
  else if (strcmp(it->word, "i") == 0)
    out->shown = SHOW_I;
  return true;
}

/* saving. one appvar, a format byte then count, then name length, name, row */

#define SLOT "FLXNAMES"

unsigned names_version;

bool names_save(void) {
  unsigned char *buf = malloc(NAMES_SAVE_MAX);
  size_t at = 2;
  int i;
  bool ok = buf != NULL;

  names_version++; /*called after every store, delete and define*/

  if (!ok)
    return false;
  buf[0] = ED_FORMAT;
  buf[1] = (unsigned char)count;
  for (i = 0; i < count && ok; i++) {
    size_t nl = strlen(vars[i].name), n;

    if (at + 1 + nl >= NAMES_SAVE_MAX) {
      ok = false;
      break;
    }
    buf[at++] = (unsigned char)(nl | (vars[i].param != 0 ? 0x80 : 0)); /* bit 7: a function, its letter follows the name */
    memcpy(buf + at, vars[i].name, nl);
    at += nl;
    if (vars[i].param != 0)
      buf[at++] = (unsigned char)vars[i].param;
    n = ed_row_save(vars[i].row, buf + at, NAMES_SAVE_MAX - at);
    ok = n > 0;
    at += n;
  }
  ok = ok && host_store_save(SLOT, buf, at);
  free(buf);
  return ok;
}

static void load(void) {
  unsigned char *buf = malloc(NAMES_SAVE_MAX);
  size_t n, at = 2;
  int want, i;

  if (buf == NULL)
    return;
  n = host_store_load(SLOT, buf, NAMES_SAVE_MAX);
  /* an older format, or more than fits: ignore it rather than guess */
  if (n < 2 || n > NAMES_SAVE_MAX || buf[0] != ED_FORMAT) {
    free(buf);
    return;
  }
  want = buf[1];
  for (i = 0; i < want && i < NAMES_MAX && at < n; i++) {
    size_t nl = buf[at++], used = 0;
    ed_row_t *row;
    char param = 0;

    if (nl & 0x80) {
      nl &= 0x7F;
      if (at + nl + 1 > n)
        break;
      param = (char)buf[at + nl];
    }
    if (nl == 0 || nl > NAME_LEN || at + nl > n)
      break;
    memcpy(vars[count].name, buf + at, nl);
    vars[count].name[nl] = '\0';
    vars[count].param = param;
    at += nl + (param != 0 ? 1 : 0);
    row = ed_row_load(buf + at, n - at, &used);
    if (row == NULL)
      break;
    vars[count].row = row;
    count++;
    at += used;
  }
  free(buf);
}

static const char *about(const char *name, const char *what);

/* the declared ones, a slot of their own: the count, then length and letters */
#define VARS_SLOT "FLXVARS"

static bool declared_save(void) {
  unsigned char buf[2 + SYM_NAMES_MAX * (NAME_LEN + 1)];
  size_t at = 1;
  int i;

  buf[0] = (unsigned char)declared_count;
  for (i = 0; i < declared_count; i++) {
    size_t nl = strlen(declared[i]);

    buf[at++] = (unsigned char)nl;
    memcpy(buf + at, declared[i], nl);
    at += nl;
  }
  return host_store_save(VARS_SLOT, buf, at);
}

static void declared_load(void) {
  unsigned char buf[2 + SYM_NAMES_MAX * (NAME_LEN + 1)];
  size_t n = host_store_load(VARS_SLOT, buf, sizeof buf), at = 1;
  int want, i;

  if (n < 1 || n > sizeof buf)
    return;
  want = buf[0];
  for (i = 0; i < want && at < n; i++) {
    int nl = buf[at++], k;
    char name[NAME_LEN + 1];

    if (nl < 2 || nl > NAME_LEN || at + (size_t)nl > n)
      break;
    memcpy(name, buf + at, (size_t)nl);
    name[nl] = '\0';
    at += (size_t)nl;
    for (k = 0; k < nl && name[k] >= 'a' && name[k] <= 'z'; k++)
      ;
    if (k == nl && names_find(name, nl) < 0 && names_builtin(name, nl) == NULL)
      declare_name(name, nl);
  }
}

/* var(rate): a name of 2 to 8 letters that stays one variable. *handled says the line had that shape. NULL when it went fine, else the message */
const char *names_declare_line(const ed_row_t *line, bool *handled) {
  char name[NAME_LEN + 2];
  int n = ed_row_call(line, "var", name, NAME_LEN + 1);

  *handled = n >= 0;
  if (n < 0)
    return NULL;
  if (n < 2 || n > NAME_LEN)
    return "var: 2-8 letters";
  if (names_builtin(name, n) != NULL)
    return about(name, ": built in");
  if (names_find(name, n) >= 0)
    return about(name, ": stored");
  if (declared_find(name, n) >= 0)
    return about(name, ": already");
  if (!declare_name(name, n))
    return "var: 8 max";
  if (!declared_save())
    return "var: not saved";
  return NULL;
}

void names_init(void) {
  ed_name_lookup = lookup;
  load();
  declared_load();
}

/* storing */

static char message[64];

static const char *about(const char *name, const char *what) {
  strcpy(message, name);
  strcat(message, what);
  return message;
}

const char *names_store_line(const ed_row_t *line, int arrow, bool *deleted) {
  char name[NAME_LEN + 1];
  int n, i;
  ed_row_t *value;

  *deleted = false;

  n = ed_row_word(line, arrow + 1, name, NAME_LEN);
  if (n < 0)
    return "name: 1-8 letters";
  if (n == 0)
    return "store: no name";
  if (names_builtin(name, n) != NULL)
    return about(name, ": built in");

  i = names_find(name, n);

  /* nothing left of the arrow means delete */
  if (arrow == 0) {
    int d = i < 0 ? declared_find(name, n) : -1;

    if (d >= 0) { /* var(rate) goes the same way */
      undeclare(d);
      declared_save();
      *deleted = true;
      return NULL;
    }
    if (i < 0)
      return about(name, ": not stored");
    names_delete(i);
    *deleted = true;
    return NULL;
  }

  if (i < 0 && count == NAMES_MAX)
    return "names: 32 max";

  value = ed_row_slice(line, 0, arrow);
  if (value == NULL)
    return "no memory";

  /* a+1 -> a, or a -> b -> a: it'd loop forever at the next keypress */
  if (i >= 0 && ed_row_reaches(value, vars[i].row)) {
    ed_row_free(value);
    return about(name, ": loop");
  }

  if (i < 0) {
    i = count++;
    strcpy(vars[i].name, name);
    vars[i].row = NULL;
  }
  ed_row_free(vars[i].row);
  vars[i].row = value;
  vars[i].param = 0; /* a value now, if it was a function */
  return NULL;
}

const char *names_define_line(const ed_row_t *line, bool *handled) {
  char name[NAME_LEN + 1], param = 0;
  int at, n, i;
  ed_row_t *body;

  *handled = false;
  at = ed_row_definition(line, name, NAME_LEN, &param);
  if (at < 0 || at >= ed_row_length(line))
    return NULL;
  *handled = true;
  n = (int)strlen(name);
  if (names_builtin(name, n) != NULL)
    return about(name, ": built in");
  if (n == 1 && name[0] == param)
    return about(name, ": param");
  body = ed_row_slice(line, at, ed_row_length(line));
  if (body == NULL)
    return "no memory";
  if (ed_row_find_char(body, '=') >= 0) {
    ed_row_free(body);
    return "body: no =";
  }
  i = names_find(name, n);
  if (i < 0 && count == NAMES_MAX) {
    ed_row_free(body);
    return "names: 32 max";
  }
  if (i >= 0 && ed_row_reaches(body, vars[i].row)) {
    ed_row_free(body);
    return about(name, ": loop");
  }
  if (i < 0) {
    i = count++;
    strcpy(vars[i].name, name);
    vars[i].row = NULL;
  }
  ed_row_free(vars[i].row);
  vars[i].row = body;
  vars[i].param = param;
  return NULL;
}
