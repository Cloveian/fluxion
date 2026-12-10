#ifndef FLUXION_INEQ_H
#define FLUXION_INEQ_H

#include "engine/ast.h"
#include "core/answer.h"

/* solve(f < g, x) and friends, run_solve hands over f - g and the sign. rel is
   < > or CH_LE / CH_GE from the editor. the answer (or a message) gets pushed.
   f stays the caller's */
void ineq_run(pcas_ast_t *f, Symbol var, char shown, char rel);

/* the answer (NULL with failure set to why), for the commands that put it in a bigger one. one_row puts the pieces side by side, "or" between. f stays the caller's */
ans_t *ineq_ans(pcas_ast_t *f, Symbol var, char shown, char rel, bool one_row, const char **failure);

/* where f is defined when the one sqrt, ln or even root in it is all that limits it and its inside is more than a line (ln(x^2 - 1)). NULL when it isn't that, f stays the caller's */
ans_t *ineq_domain_ans(pcas_ast_t *f, Symbol var, char shown, const char **failure);

/* one piece of an interval answer: lo < x < hi, x <= hi, x > lo, or x = c when
   lo and hi are the same tree. NULL for no end on that side, the bools say if the
   end is in. range( uses it too, with y. the trees are copied, not kept */
ans_t *ineq_row(char shown, pcas_ast_t *lo, bool lo_in, pcas_ast_t *hi, bool hi_in);

#endif
