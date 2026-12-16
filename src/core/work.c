#ifndef FLX_NO_STEPS

/* the steps page's state, the engine works the steps out (cas/steps.c) and shell/work.c draws them */

#include "work.h"
#include "args.h"
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "editor/editor.h"
#include "engine/cas/cas.h"

/* the soft keys, in Method order */
static const char *const method_keys[5] = { "optimal", "root", "factor", "square", "formula" };

static bool open;
static pcas_ast_t *lhs, *rhs;
static pcas_ast_t *sys[SYSTEM_MAX]; /* the equations of a system, else NULLs */
static Symbol sys_vars[SYSTEM_MAX];
static int sys_n;
static int cmd_kind = -1; /* a STEPS_ kind when the page is for tangent(, critical( and the like */
static pcas_ast_t *cmd_f, *cmd_a;
static int cmd_n; /* order of a taylor */
static char expr_kind; /* 'e' for expand, 'f' factor, 's' simplify, 0 when calc is a d/dx, limit or integral */
static pcas_ast_t *calc; /* the d/dx, limit or integral node for those steps, else NULL */
static Symbol var;
static char rel; /* 0 for an equation, else < > or l g (<= >=) */
static Method method;
static unsigned char row_level[WORK_ROWS_MAX];
static bool is_move[WORK_ROWS_MAX];
static bool kids[WORK_ROWS_MAX];
static bool folded[WORK_ROWS_MAX];
static short row_line[WORK_ROWS_MAX]; /* the steps line it's from, -1 on a text page */
static char *doc[WORK_ROWS_MAX]; /* a text page's lines */
static bool tree;
static int nrows, sel;
static unsigned off; /* a bit per method that doesn't fit, greyed out */
static unsigned gen;
static steps_t s; /* 24 lines, ~2.4 KB on the CE */
static bool prepared; /* work_prepare() filled s, compute() only takes it */

static void clear_rows(void) {
    int i;

    for(i = 0; i < nrows; i++) {
        free(doc[i]);
        doc[i] = NULL;
    }
    nrows = sel = 0;
    tree = false;
}

/* in degrees, back the way the history shows them: sin(x), not sin(pi x/180) */
static void lines_out(steps_t *st) {
    int i, j;

    for(i = 0; i < st->n; i++) {
        for(j = 0; j < st->line[i].eqs; j++) {
            step_eq_t *q = &st->line[i].eq[j];

            degrees_out(q->left); /* NULL is fine */
            degrees_out(q->right);
            degrees_out(q->pm);
            degrees_out(q->den);
        }
        degrees_out(st->line[i].by);
    }
}

bool work_hidden(int i) {
    int j, level;

    if(is_move[i]) /* goes with the line before it */
        i--;
    level = row_level[i];
    for(j = i - 1; j >= 0 && level > 0; j--) {
        if(!is_move[j] && row_level[j] < level) {
            if(folded[j])
                return true;
            level = row_level[j];
        }
    }
    return false;
}

/* the next line row from i in dir (1 or -1) that shows, -1 when therre isn't one */
static int next_line(int i, int dir) {
    for(i += dir; i >= 0 && i < nrows; i += dir)
        if(!is_move[i] && !work_hidden(i))
            return i;
    return -1;
}

static void move_sel(int dir) {
    int n = next_line(sel, dir);

    if(n >= 0)
        sel = n;
}

/* the steps and their rows, false if it doesn't do this one */
static bool compute(void) {
    bool ok, pre = prepared;
    int i;

    prepared = false;
    if(!pre)
        steps_free(&s);
    s.depth = 0;
    if(pre)
        ok = s.n > 0;
    else if(sys_n > 0)
        ok = steps_system(sys, sys_n, sys_vars, &s);
    else if(calc == NULL && rel != 0)
        ok = steps_ineq(lhs, rhs, rel, var, &s);
    else if(cmd_kind >= 0)
        ok = steps_command(cmd_kind, cmd_f, cmd_a, cmd_n, var, &s);
    else if(calc == NULL)
        ok = steps_solve(lhs, rhs, var, method, &s);
    else if(expr_kind != 0)
        ok = expr_kind == 'e' ? steps_expand(calc, &s) : expr_kind == 's' ? steps_simplify(calc, &s) : steps_factor(calc, &s);
    else
        ok = steps_calc(calc, &s);
    if(!ok)
        return false;
    if(setting_angle == ANGLE_DEGREES)
        lines_out(&s);
#ifdef COMPILE_PC
    if(getenv("FLX_STEPS") != NULL) { /* the page as one line of text, for test/app_steps.sh */
        static char text[8192];

        text[0] = '\0';
        steps_text(&s, text, sizeof text);
        printf("steps: %s\n", text);
    }
#endif
    clear_rows();
    for(i = 0; i < s.n && nrows < WORK_ROWS_MAX; i++) {
        is_move[nrows] = false;
        row_level[nrows] = s.line[i].level;
        kids[nrows] = i + 1 < s.n && s.line[i + 1].level > s.line[i].level;
        folded[nrows] = false;
        row_line[nrows] = (short)i;
        tree = tree || kids[nrows];
        nrows++;
        if(s.line[i].move != 0 && nrows < WORK_ROWS_MAX) {
            is_move[nrows] = true;
            row_level[nrows] = s.line[i].level;
            kids[nrows] = folded[nrows] = false;
            row_line[nrows] = (short)i;
            nrows++;
        }
    }
    gen++;
    return true;
}

const char *work_open(char *src) {
    pcas_ast_t *l, *r;
    char shown, sign;
    const char *why = read_equation(src, &l, &r, &var, &shown, &sign);
    int m;

    if(why != NULL)
        return why;
    rel = sign == CH_LE ? 'l' : sign == CH_GE ? 'g' : sign;
    if(setting_angle == ANGLE_DEGREES) { /* back out again in compute() */
        l = degrees_in(l);
        r = r != NULL ? degrees_in(r) : NULL;
    }
    lhs = l;
    rhs = r != NULL ? r : ast_MakeInt(0); /* solve(x^2-4) is = 0 */
    method = METHOD_OPTIMAL;
    if(!compute()) {
        work_close();
        return "no steps";
    }
    off = 0;
    for(m = 0; m < METHOD_COUNT; m++)
        if(!steps_fit(lhs, rhs, var, (Method)m))
            off |= 1u << m;
    open = true;
    return NULL;
}

const char *work_open_system(char *src) {
    char shown[SYSTEM_MAX];
    const char *why = read_system(src, sys, sys_vars, shown, &sys_n);

    if(why != NULL) {
        sys_n = 0;
        return why;
    }
    rel = 0;
    if(!compute()) {
        work_close();
        return "steps: linear only";
    }
    open = true;
    return NULL;
}

/* kind as expr_kind. the page keeps e */
static const char *open_node(pcas_ast_t *e, char kind, const char *why) {
    calc = e;
    rel = 0;
    expr_kind = kind;
    if(!compute()) {
        work_close();
        return why;
    }
    open = true;
    return NULL;
}

const char *work_open_command(int kind, pcas_ast_t *f, pcas_ast_t *a, int n, Symbol v) {
    cmd_kind = kind;
    cmd_n = n;
    cmd_f = ast_Copy(f);
    cmd_a = a != NULL ? ast_Copy(a) : NULL;
    var = v;
    rel = 0;
    if(!compute()) {
        work_close();
        return "no steps";
    }
    open = true;
    return NULL;
}

const char *work_open_expr(char kind, pcas_ast_t *e) {
    const char *why = "no steps";

    if(kind == 'e')
        why = "no steps";
    else if(kind == 's')
        why = "no steps";
    return open_node(e, kind, why);
}

const char *work_open_calc(pcas_ast_t *e) {
    return open_node(e, 0, "no steps");
}

steps_t *work_scratch(void) {
    static steps_t spare;

    return &spare;
}

steps_t *work_prepare(void) {
    steps_free(&s);
    s.depth = 0;
    return &s;
}

const char *work_open_prepared(void) {
    cmd_kind = 0; /* no method soft keys, compute() takes s as it is */
    prepared = true;
    if(!compute()) {
        work_close();
        return "no steps";
    }
    open = true;
    return NULL;
}

const char *work_open_doc(const char *const *lines, int n) {
    int i;

    clear_rows();
    steps_free(&s);
    cmd_kind = 0; /* no method soft keys */
    for(i = 0; i < n && nrows < WORK_ROWS_MAX; i++) {
        const char *t = lines[i];
        bool blue = t[0] == '!';
        const char *text = blue ? t + 1 : t[0] == '\0' ? " " : t;

        is_move[nrows] = blue;
        row_level[nrows] = 0;
        kids[nrows] = folded[nrows] = false;
        row_line[nrows] = -1;
        doc[nrows] = malloc(strlen(text) + 1);
        if(doc[nrows] == NULL)
            break;
        strcpy(doc[nrows], text);
        nrows++;
    }
    gen++;
    open = true;
    return NULL;
}

bool work_is_open(void) {
    return open;
}

void work_close(void) {
    int i;

    clear_rows();
    steps_free(&s); /* still held when nothing drew the pgae */
    ast_Cleanup(lhs);
    ast_Cleanup(rhs);
    ast_Cleanup(calc);
    lhs = rhs = calc = NULL;
    ast_Cleanup(cmd_f);
    ast_Cleanup(cmd_a);
    cmd_f = cmd_a = NULL;
    cmd_kind = -1;
    expr_kind = 0;
    for(i = 0; i < sys_n; i++)
        ast_Cleanup(sys[i]);
    sys_n = 0;
    rel = 0;
    open = false;
    gen++;
}

/* a plain solve, the only page with the method soft keys */
static bool has_methods(void) {
    return calc == NULL && rel == 0 && sys_n == 0 && cmd_kind < 0;
}

bool work_key(action_t a, bool wide) {
    if(a.op == A_SOFT && has_methods()) {
        Method m = (Method)a.n;

        /* one that doesn't fit leaves the steps as they are */
        if(m != method && !(off & (1u << m))) {
            Method was = method;

            method = m;
            if(!compute())
                method = was;
        }
        return true;
    }
    switch(a.op) {
    case A_UP:
        if(tree || wide)
            move_sel(-1);
        break;
    case A_DOWN:
        if(tree || wide)
            move_sel(1);
        break;
    case A_RIGHT: /* open it, enter flips it */
    case A_ENTER:
        if(!tree)
            return false;
        if(kids[sel])
            folded[sel] = a.op == A_ENTER ? !folded[sel] : false;
        break;
    case A_LEFT: /* close it, on a working line go up to the line above and close that */
        if(!tree)
            return false;
        if(kids[sel] && !folded[sel]) {
            folded[sel] = true;
        } else if(row_level[sel] > 0) {
            int j = sel - 1;

            while(j > 0 && (is_move[j] || row_level[j] >= row_level[sel]))
                j--;
            sel = j;
            folded[sel] = true;
        }
        break;
    case A_CLEAR: case A_ESC:
        work_close();
        break;
    default:
        return false;
    }
    return true;
}

const char *const *work_softkeys(void) {
    return has_methods() ? method_keys : NULL;
}

int work_method(void) { return (int)method; }
unsigned work_off(void) { return off; }
unsigned work_generation(void) { return gen; }
int work_rows(void) { return nrows; }
bool work_row_move(int i) { return is_move[i]; }
int work_row_level(int i) { return row_level[i]; }
bool work_row_kids(int i) { return kids[i]; }
bool work_row_folded(int i) { return folded[i]; }
int work_row_line(int i) { return row_line[i]; }
const char *work_row_text(int i) { return doc[i]; }
Symbol work_var(void) { return var; }
bool work_tree(void) { return tree; }
int work_selected(void) { return sel; }

const step_t *work_row_step(int i) {
    return row_line[i] >= 0 ? &s.line[row_line[i]] : NULL;
}

const steps_t *work_steps(void) {
    return s.n > 0 ? &s : NULL;
}

void work_release(void) {
    steps_free(&s);
}

void work_fold_all(bool on) {
    int i;

    for(i = 0; i < nrows; i++)
        folded[i] = kids[i] && on;
}

void work_pick(int i) {
    sel = i;
    folded[i] = kids[i] && !folded[i];
}

#else /* a build with no steps: nothing opens, nothing is on the page */

#include "work.h"

const char *work_open(char *src) {
    (void)src;
    return "no steps";
}

const char *work_open_system(char *src) {
    (void)src;
    return "no steps";
}

const char *work_open_command(int kind, pcas_ast_t *f, pcas_ast_t *a, int n, Symbol var) {
    (void)kind;
    (void)f;
    (void)a;
    (void)n;
    (void)var;
    return "no steps";
}

const char *work_open_expr(char kind, pcas_ast_t *e) {
    (void)kind;
    ast_Cleanup(e);
    return "no steps";
}

const char *work_open_calc(pcas_ast_t *e) {
    ast_Cleanup(e);
    return "no steps";
}

steps_t *work_prepare(void) {
    return NULL;
}

steps_t *work_scratch(void) {
    return NULL;
}

const char *work_open_prepared(void) {
    return "no steps";
}

const char *work_open_doc(const char *const *lines, int n) {
    (void)lines;
    (void)n;
    return "no steps";
}

bool work_is_open(void) {
    return false;
}

void work_close(void) {
}

bool work_key(action_t a, bool wide) {
    (void)a;
    (void)wide;
    return false;
}

const char *const *work_softkeys(void) {
    return NULL;
}

int work_method(void) {
    return 0;
}

unsigned work_off(void) {
    return 0;
}

unsigned work_generation(void) {
    return 0;
}

int work_rows(void) {
    return 0;
}

const steps_t *work_steps(void) {
    return NULL;
}

Symbol work_var(void) {
    return SYM_X;
}

void work_release(void) {
}

#endif
