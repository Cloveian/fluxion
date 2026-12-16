#ifndef FLX_NO_DISCRIMINANT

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

/* b^2 - 4ac of a quadratic in var, the coefficients can be letters: 12x^2-36x+c -> -48c+1296 */
static ans_t *discriminant_of(pcas_ast_t *f, Symbol var, const char **message) {
    pcas_ast_t *c[3] = { NULL }, *d;
    ans_t *out = NULL;
    int i;

    if(poly_coefs(f, var, c) != 2) {
        *message = "not a quadratic";
    } else {
        d = ast_MakeBinary(OP_ADD,
                           ast_MakeBinary(OP_POW, c[1] != NULL ? c[1] : ast_MakeInt(0), ast_MakeInt(2)),
                           ast_MakeBinary(OP_MULT, ast_MakeInt(-4), ast_MakeBinary(OP_MULT, c[2], c[0] != NULL ? c[0] : ast_MakeInt(0))));
        c[0] = c[1] = c[2] = NULL; /* d took them */
        simplify(d, SIMP_ALL);
        if(!pcas_cancelled)
            out = values_ans(&d, 1);
        ast_Cleanup(d);
    }
    for(i = 0; i < 3; i++)
        ast_Cleanup(c[i]);
    return out;
}

static ans_t *discriminant_calc(polyfn_job_t *j) {
    return discriminant_of(j->a[0], j->var, j->message);
}

const polyfn_cmd_t polyfn_discriminant_cmd = { "discriminant", "discriminant(f [,x])", 1, 2, 1, discriminant_calc, NULL, NULL };

#endif
