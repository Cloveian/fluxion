#ifndef FLX_NO_PARABOLA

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

/* a(x-r1)(x-r2) from two roots + vertex y (vertex is halfway between), or a(x-h)^2 + k from vertex and a point. expanded */
static void parabola_run(char *src) {
    pcas_ast_t *a[4] = { NULL }, *h, *den, *e = NULL, *x;
    pcas_error_t err = E_SUCCESS;
    const char *message = NULL;
    ans_t *out = NULL;
    clock_t start;
    int n, i;

    n = args_read_forms(src, a, 4, -1, FORM_TUPLES, &message, &err);
    if(n != 3 && n != 4) {
        for(i = 0; i < n; i++)
            ast_Cleanup(a[i]);
        push_ans(NULL, n < 0 ? (message != NULL ? message : error_text[err]) : "parabola(r1, r2, vy)", 0);
        return;
    }
    start = clock();
    x = ast_MakeSymbol(SYM_X);
    if(n == 3) {
        h = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(a[0]), ast_Copy(a[1])), ast_MakeInt(2));
        den = ast_MakeBinary(OP_MULT, minus(ast_Copy(h), ast_Copy(a[0])), minus(h, ast_Copy(a[1])));
    } else {
        h = ast_Copy(a[0]);
        den = ast_MakeBinary(OP_POW, minus(ast_Copy(a[2]), ast_Copy(h)), ast_MakeInt(2));
    }
    simplify(den, SIMP_ALL);
    if(den == NULL) {
        /* oom, "no memory" gets set below */
    } else if(is_ast_int(den, 0)) {
        message = n == 3 ? "roots: need two" : "point: on the axis";
    } else if(n == 3) {
        /* k / ((h - r1)(h - r2)) in front of the two factors */
        e = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(a[2]), ast_Copy(den)),
                           ast_MakeBinary(OP_MULT, minus(ast_Copy(x), ast_Copy(a[0])), minus(ast_Copy(x), ast_Copy(a[1]))));
    } else {
        /* (py - k) / (px - h)^2 in front of (x - h)^2, then + k */
        e = ast_MakeBinary(OP_ADD,
                           ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, minus(ast_Copy(a[3]), ast_Copy(a[1])), ast_Copy(den)),
                                          ast_MakeBinary(OP_POW, minus(ast_Copy(x), ast_Copy(h)), ast_MakeInt(2))),
                           ast_Copy(a[1]));
    }
    if(e != NULL) {
        polyfn_multiply_out(e);
        if(!pcas_cancelled)
            out = solutions_ans('y', &e, 1);
    }
    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "no memory" : "break";
    push_ans(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));

    ast_Cleanup(e);
    ast_Cleanup(den);
    if(n == 4) /* n == 3 gave h to minus() */
        ast_Cleanup(h);
    ast_Cleanup(x);
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
}

const polyfn_cmd_t polyfn_parabola_cmd = { "parabola", "parabola(r1, r2, vy)", 0, 0, -1, NULL, NULL, parabola_run };

#endif
