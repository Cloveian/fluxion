#ifndef PARSER_H_
#define PARSER_H_

#include "ast.h"
#include "error.h"

#define is_tok_unary_operator(tok)    ((tok) >= TOK_NEGATE && (tok) <= TOK_FACTORIAL)
#define is_tok_binary_operator(tok)   ((tok) >= TOK_PLUS && (tok) <= TOK_ROOT)
#define is_tok_operator(tok) (is_tok_unary_operator(tok) || is_tok_binary_operator(tok))

#define is_tok_unary_function(tok)    ((tok) >= TOK_INT && (tok) <= TOK_TANH_INV)
#define is_tok_nary_function(tok)     ((tok) == TOK_LOG_BASE || (tok) == TOK_DERIV || ((tok) >= TOK_GCD && (tok) <= TOK_APPLY))
#define is_tok_function(tok)          (is_tok_unary_function(tok) || is_tok_nary_function(tok))

/*Ti Tokens, used for reading from yvars*/
typedef enum _TokenType {
    TOK_NUMBER, TOK_SYMBOL, /*numbers, variables, pi, e*/

    TOK_PLUS, TOK_MINUS,
    TOK_MULTIPLY, TOK_DIVIDE,
    TOK_FRACTION, /*special n/d for ti pretty print*/
    TOK_PROPER,   /*special Un/d for ti pretty print*/
    TOK_POWER,
    TOK_SCIENTIFIC,
    TOK_ROOT,

    /*Unary*/
    TOK_NEGATE,
    TOK_RECIPROCAL, TOK_SQUARE, TOK_CUBE,
    TOK_PERCENT, /*Fluxion*/
    TOK_FACTORIAL,

    TOK_LOG_BASE,
    TOK_DERIV,
    TOK_GCD, TOK_LCM, TOK_NCR, TOK_NPR,
    TOK_LIMIT, /*Fluxion*/
    TOK_INTEGRAL, /*Fluxion*/
    TOK_MOD, TOK_MIN, TOK_MAX, TOK_APPLY, /*Fluxion: two arguments, apply(F,x) is the function f called on x*/

    TOK_INT, TOK_ABS,
    TOK_CEIL, TOK_ROUND, TOK_SIGN, TOK_CONJ, TOK_RE, TOK_IM, TOK_ARG, /*Fluxion: one*/

    TOK_SQRT, TOK_CUBED_ROOT,

    TOK_LN, TOK_E_TO_POWER,
    TOK_LOG, TOK_10_TO_POWER,

    TOK_SIN, TOK_SIN_INV,
    TOK_COS, TOK_COS_INV,
    TOK_TAN, TOK_TAN_INV,
    TOK_COT, TOK_SEC, TOK_CSC,
    TOK_COT_INV, TOK_SEC_INV, TOK_CSC_INV, /*Fluxion*/
    TOK_SINH, TOK_SINH_INV,
    TOK_COSH, TOK_COSH_INV,
    TOK_TANH, TOK_TANH_INV,

    TOK_OPEN_PAR, TOK_CLOSE_PAR, TOK_COMMA, TOK_PERIOD,

    TOK_INF, /*Fluxion. read_type takes the first match, so before the i*/
    TOK_DNE, /*Fluxion*/
    TOK_IMAG,

    TOK_EULER, TOK_PI, TOK_THETA,

    AMOUNT_TOKENS, TOK_INVALID
} TokenType;

#define MAX_IDENTIFIER_LEN 9 /*Fluxion: 7 upstream, integral( is 9*/

struct Identifier {
    uint8_t length;
    uint8_t bytes[MAX_IDENTIFIER_LEN];
};

extern struct Identifier ti_table[AMOUNT_TOKENS];
extern struct Identifier str_table[AMOUNT_TOKENS];

pcas_ast_t *parse(const uint8_t *equation, unsigned length, struct Identifier *lookup, pcas_error_t *e);
uint8_t *export_to_binary(pcas_ast_t *e, unsigned *len, struct Identifier *lookup, pcas_error_t *err);
int inf_sign(pcas_ast_t *e); /*Fluxion*/

#endif