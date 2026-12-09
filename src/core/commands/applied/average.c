#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/commands/geom.h"

/* average( and its steps */

ans_t *applied_average(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *e, *width;
    ans_t *out;

    if(ast_Compare(a, b)) {
        *message = "a = b";
        return NULL;
    }
    width = minus(ast_Copy(b), ast_Copy(a));
    simplify(width, SIMP_ALL);
    if(applied_rec != NULL && applied_rec->n == 0) {
        step_t *l = steps_eq_typed(applied_rec, applied_typed_minus(ast_Copy(b), ast_Copy(a)), ast_Copy(width));

        if(l != NULL) {
            steps_rule(l, "average = int f dx / (b - a)");
            applied_rec_base = applied_rec->n;
        }
    }
    e = ast_MakeBinary(OP_DIV, applied_integral_of(ast_Copy(f), var, a, b), width);
    out = applied_integral_answer("average =", e, message);
    ast_Cleanup(e);
    return out;
}
