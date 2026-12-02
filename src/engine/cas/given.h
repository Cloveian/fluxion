/*Fluxion: given(), answers from facts about a function nobody wrote down. not in upstream PineappleCAS.*/

#ifndef GIVEN_H_
#define GIVEN_H_

#include "cas.h"
#include "steps.h"

#define GIVEN_FACTS 6

/*
integrals of an unknown function from known integrals. lhs[i] = rhs[i] for i < n are the facts, an integral( of f (or a sum of
integrals, constants and numbers times them) on the left and a value on the right, target is the same kind of expression to
find. each integral from a to b is F(b) - F(a) with F the unknown antiderivative of its function (the integration letter
doesn't matter, linear in the integrand), the target is written as a combination of the facts by elimination.
the answer worked out (new), NULL with *why set when there isn't one. st is filled with the page when it isn't NULL
*/
pcas_ast_t *given_integrals(pcas_ast_t **lhs, pcas_ast_t **rhs, int n, pcas_ast_t *target, steps_t *st, const char **why);

#endif
