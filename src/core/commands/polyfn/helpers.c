#include "core/commands/polyfn/polyfn_cmds.h"
#include "core/commands/polyfn.h"
#include "core/commands/geom.h"
#include "core/form.h"
#include "core/work.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/settings.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

#define SIMP_BASIC (SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL)

/* a letter on its own (or theta), so it can be the variable */
bool polyfn_is_var(const pcas_ast_t *e) {
    return e->type == NODE_SYMBOL
           && ((e->op.symbol >= SYM_A && e->op.symbol <= SYM_Z) || e->op.symbol == SYM_THETA);
}

/* e multiplied out the way expand( does it */
void polyfn_multiply_out(pcas_ast_t *e) {
    simplify(e, SIMP_BASIC);
    expand(e, EXP_ALL);
    simplify(e, SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS);
}
