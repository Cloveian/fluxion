#include "form.h"

#include "engine/ast.h"
#include "engine/cas/cas.h"
#include "engine/cas/steps.h"

/* what enter gives. [2nd][enter] cycles through them, [alpha][enter] jumps to
   decimal and back. it's a mode (ui.md): changing it redoes the last answer and
   everything after comes out that way too */
static form_t form = FORM_HAND;
static const char *const form_names[FORM_COUNT] = { NULL, "expanded", "factored", "decimal" };
static unsigned short simp_flags = SIMP_ALL;
static unsigned char canon_flags = CANONICAL_ALL;

form_t form_get(void) { return form; }
void form_put(form_t f) { form = f; }
const char *form_name(form_t f) { return form_names[f]; }
unsigned char form_canon(void) { return canon_flags; }
bool form_rationalize(void) { return (canon_flags & CANONICAL_RATIONALIZE) != 0; }
void form_toggle_rationalize(void) { canon_flags ^= CANONICAL_RATIONALIZE; }
unsigned short form_simp(void) { return simp_flags; }
void form_simp_toggle(unsigned short bit) { simp_flags ^= bit; }

/* would anyone multiply this out by hand. a cube at most, and not a page of it.
   (x+1)^7 was minutes on the calculator before expand collected as it went,
   and it'd be silly to pay that just to find out it didn't get smaller */
static bool worth_expanding(const pcas_ast_t *e) {
    const pcas_ast_t *k;

    if(e->type != NODE_OPERATOR)
        return true;
    if(optype(e) == OP_POW) {
        const pcas_ast_t *base = e->op.operator.base, *exp = base != NULL ? base->next : NULL;

        if(base != NULL && base->type == NODE_OPERATOR && exp != NULL && exp->type == NODE_NUMBER
           && mp_rat_compare_value(exp->op.num, 3, 1) > 0)
            return false;
    }
    for(k = e->op.operator.base; k != NULL; k = k->next)
        if(!worth_expanding(k))
            return false;
    return true;
}

/* a root anywhere, a ^ with a fraction up top or a root node. comdenom rationalizes
   those into a mess, so the by hand fraction only keeps them if they got smaller */
static bool has_root(const pcas_ast_t *e) {
    const pcas_ast_t *k;

    if(e->type != NODE_OPERATOR)
        return false;
    if(optype(e) == OP_ROOT)
        return true;
    if(optype(e) == OP_POW && e->op.operator.base != NULL) {
        const pcas_ast_t *exp = e->op.operator.base->next;

        if(exp != NULL && (exp->type != NODE_NUMBER || !mp_rat_is_integer(exp->op.num)))
            return true;
    }
    for(k = e->op.operator.base; k != NULL; k = k->next)
        if(has_root(k))
            return true;
    return false;
}

/* the form on top of a plain simplify, the same steps the commands take */
void form_apply(pcas_ast_t *e) {
    switch(form) {
    case FORM_EXPANDED:
        expand(e, EXP_ALL);
        simplify(e, SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS);
        break;
    case FORM_FACTORED:
        comdenom(e, true);
        factor(e, FAC_ALL);
        simplify(e, SIMP_BASIC | SIMP_EVAL);
        break;
    case FORM_DECIMAL:
        approx(e);
        simplify(e, SIMP_BASIC | SIMP_EVAL);
        break;
    default: {
        /* by hand. (x+1)^2 - (x-1)^2 is 4x and (x+2)(x-2) is x^2 - 4, but (x+1)^2
           stays as it is: multiply out, keep it only if it got smaller. the
           nspire does about the same thing */
        pcas_ast_t *x;

        if(steps_size(e) > 60 || !worth_expanding(e))
            break;
        x = ast_Copy(e);
        if(x == NULL)
            break;
        expand(x, EXP_ALL);
        simplify(x, SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS);
        if(!pcas_cancelled && steps_size(x) < steps_size(e))
            replace_node(e, x);
        else
            ast_Cleanup(x);
        break;
    }
    }

    /* and one fraction, x/2 + 1/3 is (3x+2)/6 and 1/x + 1/(x+1) is (2x+1)/(x(x+1)),
       bottom factored and top multiplied out like the nspire. kept only if it's not
       bigger, sqrt(2)/2 + 1/2 came out as ((sqrt(2)+2)sqrt(2))/4 otherwise. not a trig
       family either, pi/6 + 2pi n reads better as a sum */
    if(form == FORM_HAND && !pcas_cancelled && !has_symbol(e, SYM_N)) {
        pcas_ast_t *x = ast_Copy(e);

        if(x == NULL)
            return;
        comdenom(x, true);
        if(isoptype(x, OP_DIV) && cancel_fractions(x)) /* (x^2 + 3x + 2)/(x + 1) shares a factor, x + 2 */
            simplify(x, SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS);
        if(isoptype(x, OP_DIV)) {
            expand(ast_ChildGet(x, 0), EXP_ALL);
            simplify(ast_ChildGet(x, 0), SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS);
            if(has_operator(ast_ChildGet(x, 0), OP_COS) || has_operator(ast_ChildGet(x, 0), OP_COSH)) /*cos^2 + sin^2 over cos^2 is 1 over cos^2*/
                simplify(ast_ChildGet(x, 0), SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS | SIMP_ID_TRIG | SIMP_ID_HYPERBOLIC);
        }
        if(!pcas_cancelled && (steps_size(x) <= steps_size(e) || !has_root(x)))
            replace_node(e, x);
        else
            ast_Cleanup(x);
    }
}
