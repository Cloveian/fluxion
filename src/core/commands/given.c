#ifndef FLX_NO_GIVEN

#include "core/commands/given.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/form.h"
#include "core/work.h"
#include "engine/cas/given.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

#define PIECES_MAX (GIVEN_FACTS + 2) /* one over, so too many facts is told apart */

/* a decimal point in a digit run, 9.2 and not x.y: the facts are given that way so the answer is */
static bool has_decimal(const char *s) {
    int i;

    for(i = 1; s[0] != '\0' && s[i] != '\0'; i++)
        if(s[i] == '.' && s[i - 1] >= '0' && s[i - 1] <= '9' && s[i + 1] >= '0' && s[i + 1] <= '9')
            return true;
    return false;
}

/* a number, or numbers over and times numbers: 27/5, -3/8 */
static bool plain_number(const pcas_ast_t *e) {
    const pcas_ast_t *c;

    if(e->type == NODE_NUMBER)
        return true;
    if(!isoptype(e, OP_DIV) && !isoptype(e, OP_MULT))
        return false;
    for(c = e->op.operator.base; c != NULL; c = c->next)
        if(!plain_number(c))
            return false;
    return true;
}

/* F(, G( and H( in the line as max(F, ...: the parser has no unknown function, max with a letter first is what given( reads as f(u). a new string, 6 out for every 2 in */
static char *calls_as_max(const char *s) {
    char *out = malloc(3 * strlen(s) + 1), *o = out;

    if(out == NULL)
        return NULL;
    for(; *s != '\0'; s++) {
        if((*s == 'F' || *s == 'G' || *s == 'H') && s[1] == '(') { /* xF(2) is x times f(2) */
            memcpy(o, "max(", 4);
            o += 4;
            *o++ = *s;
            *o++ = ',';
            s++;
        } else {
            *o++ = *s;
        }
    }
    *o = '\0';
    return out;
}

/* the facts and the target out of src, the answer (new) or what's wrong. st gets the steps when it isn't NULL. *decimal says the facts were written with decimals */
static pcas_ast_t *solve_given(char *src, steps_t *st, const char **why, bool *decimal) {
    pcas_ast_t *lhs[GIVEN_FACTS] = { NULL }, *rhs[GIVEN_FACTS] = { NULL }, *target = NULL, *answer = NULL;
    char *rewritten = args_calls(src), *buf, *piece[PIECES_MAX], *eq;
    pcas_error_t err = E_SUCCESS;
    int n, i, depth, facts = 0;
    char *s;

    buf = calls_as_max(rewritten != NULL ? rewritten : src);
    free(rewritten);
    if(buf == NULL) {
        *why = "no memory";
        return NULL;
    }
    *why = NULL;
    *decimal = has_decimal(buf);
    n = args_split(buf, piece, PIECES_MAX);
    if(n < 2 || n > GIVEN_FACTS + 1) {
        *why = n > GIVEN_FACTS + 1 || n == 0 ? "given: 8 facts" : "given(fact, ..., target)";
        goto done;
    }
    for(i = 0; i < n - 1; i++) {
        eq = NULL;
        for(s = piece[i], depth = 0; *s != '\0'; s++) {
            if(*s == '(')
                depth++;
            else if(*s == ')')
                depth--;
            else if(*s == '=' && depth == 0) {
                eq = s;
                break;
            }
        }
        if(eq == NULL) {
            *why = "facts: x = value";
            goto done;
        }
        *eq = '\0';
        lhs[i] = args_parse(piece[i], &err);
        rhs[i] = err == E_SUCCESS ? args_parse(eq + 1, &err) : NULL;
        facts = i + 1;
        if(err != E_SUCCESS || lhs[i] == NULL || rhs[i] == NULL) {
            *why = error_text[err == E_SUCCESS ? E_GENERIC : err];
            goto done;
        }
    }
    target = args_parse(piece[n - 1], &err);
    if(err != E_SUCCESS || target == NULL) {
        *why = error_text[err == E_SUCCESS ? E_GENERIC : err];
        goto done;
    }
    answer = given_solve(lhs, rhs, n - 1, target, st, why);
    if(st != NULL && *decimal)
        st->decimal = true;
done:
    for(i = 0; i < GIVEN_FACTS && i < facts; i++) {
        ast_Cleanup(lhs[i]);
        ast_Cleanup(rhs[i]);
    }
    ast_Cleanup(target);
    free(buf);
    return answer;
}

bool given_run(const char *cmd, char *src) {
    const char *why = NULL;
    pcas_ast_t *answer, *shown;
    ans_t *out = NULL;
    bool decimal = false;
    clock_t start = clock();

    if(cmd == NULL || strcmp(cmd, "given") != 0)
        return false;
    answer = solve_given(src, NULL, &why, &decimal);
    if(pcas_cancelled && answer == NULL)
        why = pcas_oom ? "no memory" : "break";
    if(answer != NULL && decimal && plain_number(answer)) { /* typed 9.2, so 5.4 and not 27/5 */
        approx(answer);
        simplify(answer, SIMP_BASIC | SIMP_EVAL);
        shown = ast_Copy(answer);
        if(pcas_cancelled) { /* oom, the tree is part there */
            ast_Cleanup(shown);
            ast_Cleanup(answer);
            answer = NULL;
            why = pcas_oom ? "no memory" : "break";
        } else {
            out = ans_expr(shown, true);
        }
    } else if(answer != NULL) {
        out = value_ans(answer);
    }
    push_ans(out, answer != NULL ? NULL : why, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    ast_Cleanup(answer);
    return true;
}

const char *given_work(const char *cmd, char *src) {
    const char *why = NULL, *result = NULL;
    pcas_ast_t *answer;
    steps_t *st;
    bool decimal;

    if(cmd == NULL || strcmp(cmd, "given") != 0)
        return "no steps";
    st = work_prepare();
    answer = solve_given(src, st, &why, &decimal);
    if(answer == NULL) {
        steps_free(st);
        return why != NULL ? why : "no steps";
    }
    ast_Cleanup(answer);
    result = st->n > 0 ? work_open_prepared() : "no steps";
    if(result != NULL)
        steps_free(st);
    return result;
}

#endif
