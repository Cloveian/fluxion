#include "core/pick.h"
#include "core/core.h"
#include "core/history.h"
#include "core/run.h"
#include "core/form.h"
#include "engine/cas/cas.h"
#include "render/chars.h"

#include <string.h>

/* the Tools rows that do something, no [x] in front */
bool is_action(const item_t *it) {
    return strcmp(it->label, "clear history") == 0 || strcmp(it->label, "show steps") == 0;
}

/* Tools - which simplifier bit each setting maps to, 0 if it isnt one */
unsigned short setting(const item_t *it) {
    static const struct { const char *label; unsigned short bit; } ids[] = {
        { "basic identities",       SIMP_ID_GENERAL },
        { "trig identities",        SIMP_ID_TRIG },
        { "hyperbolic identities",  SIMP_ID_HYPERBOLIC },
        { "complex identities",     SIMP_ID_COMPLEX },
        { "trig constants",         SIMP_ID_TRIG_CONSTANTS },
        { "inverse trig constants", SIMP_ID_TRIG_INV_CONSTANTS },
    };
    unsigned i;

    for(i = 0; i < sizeof ids / sizeof ids[0]; i++)
        if(strcmp(it->label, ids[i].label) == 0)
            return ids[i].bit;
    return 0;
}

bool setting_on(const item_t *it) {
    return (form_simp() & setting(it)) != 0;
}

void type_text(editor_t *e, const char *s) {
    for(; *s != '\0'; s++)
        ed_insert_char(e, *s);
}

/* x^2, x^-1. make an exponent with this in it, then step back out */
static void power_of(editor_t *e, const char *what) {
    ed_insert(e, ED_POW, NULL);
    type_text(e, what);
    ed_right(e);
}

/* the typing ones into e, false if a isn't typing */
bool type_action(editor_t *e, action_t a) {
    switch(a.op) {
    case A_CHAR:     ed_insert_char(e, (char)a.n); break;
    case A_FUNC:     ed_insert(e, ED_FUNC, a.s); break;
    case A_TEMPLATE: ed_insert(e, (ed_kind_t)a.n, NULL); break;
    case A_POWER:    power_of(e, a.s); break;
    case A_TYPE:
        type_text(e, a.s);
        if(a.n != 0)
            ed_insert(e, (ed_kind_t)a.n, NULL);
        break;
    default:
        return false;
    }
    return true;
}

/*
    what picking an item does, worked out from its engine syntax (catalog.c).
    returns false if the editor can't do it yet. with dry set, only checks.
*/
bool pick_into(editor_t *into, const item_t *it, bool dry) {
    const char *s = it->engine;

    if(it->have == HAVE_NO)
        return false;

    if(it->kind == ITEM_SETTING) {
        unsigned short bit = setting(it);

        if(strcmp(it->label, "clear history") == 0) {
            if(!dry)
                history_clear();
            return true;
        }
        if(strcmp(it->label, "show steps") == 0) {
            if(!dry)
                show_steps();
            return true;
        }
        if(bit == 0)
            return false;
        if(!dry)
            form_simp_toggle(bit);
        return true;
    }

    if(s == NULL)
        return false;

    if(it->kind == ITEM_CHAR) {
        static const struct { const char *engine; char c; } chars[] = {
            { "pi", CH_PI }, { "e", CH_EULER }, { "i", CH_IMAG }, { "theta", CH_THETA }, { "inf", CH_INF }, { "!", '!' }, { "%", '%' },
            { ".", '.' }, { "-", ED_NEG }, { "[E]", ED_SCI }, { "+", ED_PLUS }, { "_", ED_SUB },
            { "*", ED_TIMES }, { "/", ED_DIVIDE }, { "(", '(' }, { ")", ')' }, { ",", ',' },
            { "=", '=' }, { "X", 'x' },
        };
        static const char neg_one[] = { ED_NEG, '1', '\0' };
        unsigned i;

        if(strcmp(s, "^2") == 0 || strcmp(s, "^(-1)") == 0) {
            if(!dry)
                power_of(into, s[1] == '2' ? "2" : neg_one);
            return true;
        }
        for(i = 0; i < sizeof chars / sizeof chars[0]; i++)
            if(strcmp(s, chars[i].engine) == 0) {
                if(!dry)
                    ed_insert_char(into, chars[i].c);
                return true;
            }
        return false;   /* 0-9 and A-Z, a whole row of keys */
    }

    {
        static const struct { const char *engine; ed_kind_t kind; } shapes[] = {
            { "($)^($)", ED_POW }, { "sqrt($)", ED_SQRT }, { "abs($)", ED_ABS },
            { "logb($,$)", ED_LOGB }, { "($)/($)", ED_FRAC }, { "($)", ED_PARENS },
        };
        unsigned i;

        for(i = 0; i < sizeof shapes / sizeof shapes[0]; i++) {
            if(strcmp(s, shapes[i].engine) == 0) {
                if(!dry)
                    ed_insert(into, shapes[i].kind, NULL);
                return true;
            }
        }
    }

    if(strcmp(s, "($)root($)") == 0) {
        if(!dry) {
            ed_insert(into, ED_NROOT, NULL);
            if(strcmp(it->label, "cbrt") == 0) {
                ed_insert_char(into, '3');
                ed_down(into);
            }
        }
        return true;
    }
    if(strcmp(s, "e^($)") == 0 || strcmp(s, "10^($)") == 0) {
        if(!dry) {
            if(s[0] == 'e') {
                ed_insert_char(into, CH_EULER);
            } else {
                ed_insert_char(into, '1');
                ed_insert_char(into, '0');
            }
            ed_insert(into, ED_POW, NULL);
        }
        return true;
    }
    if(strcmp(s, "deriv($,X,X)") == 0) {
        if(!dry)
            ed_insert(into, ED_FUNC, "deriv");
        return true;
    }
    /* the templates with more than 2 slots */
    {
        const char *t = strcmp(s, "deriv($,X,$)") == 0 ? "derivat" : strcmp(s, "limit($,X,$)") == 0 ? "limit" : strcmp(s, "integral($,X)") == 0 ? "integral" : NULL;

        if(t != NULL) {
            if(!dry)
                ed_insert(into, ED_TMPL, t);
            return true;
        }
    }

    /* name($), the functions plus the commands the app runs itself */
    {
        const char *paren = strchr(s, '(');
        char name[13]; /* *dih*scriminant */
        size_t n = paren != NULL ? (size_t)(paren - s) : 0;

        /* gcd($,$) and co are one slot too, the comma just gets typed in it */
        if(n == 0 || n >= sizeof name || (strcmp(paren, "($)") != 0 && strcmp(paren, "($,$)") != 0))
            return false;
        memcpy(name, s, n);
        name[n] = '\0';
        if(it->kind == ITEM_COMMAND && (strcmp(paren, "($)") != 0 || !ed_is_command(name)))
            return false;
        if(!dry) {
            bool ncr = strcmp(name, "nCr") == 0;
            bool tmpl = ncr || strcmp(name, "sum") == 0 || strcmp(name, "product") == 0;

            ed_insert(into, tmpl ? ED_TMPL : ED_FUNC, ncr ? "ncr" : name);
        }
        return true;
    }
}

bool pick(const item_t *it, bool dry) {
    return pick_into(&core.ed, it, dry);
}
