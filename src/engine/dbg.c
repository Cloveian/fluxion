#include "dbg.h"

#ifdef DEBUG
#ifndef COMPILE_PC

void ti_debug(const char *format, ...) {
    va_list args;
    va_start(args, format);

    vsprintf(dbgout, format, args);

    va_end(args);
}

#endif
#endif

const char *operators[AMOUNT_OPS] = {
    "+", "*", "/", "^", "root", "log", "deriv", "!", "int",
    "abs", "sin", "asin", "cos", "acos", "tan", "atan",
    "cot", "sec", "csc",
    "acot", "asec", "acsc",
    "sinh", "asinh", "cosh", "acosh", "tanh", "atanh",
    "gcd", "lcm", "nCr", "nPr",
    "limit", "integral",
    "mod", "min", "max", "ceil", "round", "sign", "conj", "re", "im", "arg", "apply"
};

const char *symbols[SYM_DNE - SYM_IMAG + 1] = {
    "i", "pi", "e", "theta", "inf", "dne"
};

void _print_tree(pcas_ast_t *e, unsigned indent, unsigned index) {
    unsigned i;

    if(e == NULL)
        return;

    for(i = 0; i < indent * index; i++)
        DBG((" "));

    switch(e->type) {
    case NODE_NUMBER: {
        char *num;

        if(!is_approx(e) && !mp_rat_is_integer(e->op.num)) { /*exact a/b*/
            int len = mp_rat_string_len(e->op.num, RADIX);

            num = malloc(len);
            if(num != NULL && mp_rat_to_string(e->op.num, RADIX, num, len) != MP_OK)
                num[0] = '\0';
        } else {
            num = num_ToString(e->op.num, 6);
        }
        DBG(("NUMBER: %s\n", num));
        free(num);
        break;
    } case NODE_SYMBOL:
        if(e->op.symbol >= SYM_IMAG && e->op.symbol <= SYM_DNE)
            DBG(("SYMBOL: %s\n", symbols[e->op.symbol - SYM_IMAG]));
        else if(sym_name(e->op.symbol) != NULL)
            DBG(("SYMBOL: %s\n", sym_name(e->op.symbol)));
        else
            DBG(("SYMBOL: %c\n", e->op.symbol));
        break;
    case NODE_OPERATOR: {
        pcas_ast_t *current;
        DBG(("OPERATOR: %s\n", operators[optype(e)]));
        for(current = opbase(e); current != NULL; current = current->next) {
            _print_tree(current, indent, index + 1);
        }
        break;
    }
    }
}

void dbg_print_tree(pcas_ast_t *e, unsigned indent) {
    _print_tree(e, indent, 0);
}

unsigned dbg_count_nodes(pcas_ast_t *e) {
    unsigned amount = 1;

    if(e->type == NODE_OPERATOR) {
        pcas_ast_t *current;
        for(current = opbase(e); current != NULL; current = current->next)
            amount += dbg_count_nodes(current);
    }

    return amount;
}