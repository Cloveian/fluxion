#ifndef AST_H_
#define AST_H_

#include "imath/imrat.h"
#include "error.h"

#include <stdlib.h>
#include <stdbool.h>

#define LSIZE unsigned
#define RADIX 10

typedef enum {
    NODE_NUMBER, NODE_SYMBOL, NODE_OPERATOR
} NodeType;

#define is_op_commutative(op) ((op) == OP_ADD || (op) == OP_MULT)

#define is_op_operator(op) ((op) >= OP_ADD && (op) <= OP_LOG)
#define is_op_function(op) ((op) >= OP_INT && (op) <= OP_TANH_INV)

#define is_op_nary(op) ((op) >= OP_ADD && (op) <= OP_LOG)
#define is_op_unary(op) ((op) >= OP_FACTORIAL && (op) <= OP_TANH_INV)

typedef enum {
    /*nary*/
    OP_ADD,
    OP_MULT, OP_DIV,

    OP_POW, OP_ROOT,
    OP_LOG,

    /*1st child = f(var), 2nd child = var, 3rd child = value for var*/
    OP_DERIV,

    /*Unary*/
    OP_FACTORIAL,

    OP_INT, OP_ABS,

    OP_SIN, OP_SIN_INV,
    OP_COS, OP_COS_INV,
    OP_TAN, OP_TAN_INV,
    OP_COT, OP_SEC, OP_CSC,
    OP_COT_INV, OP_SEC_INV, OP_CSC_INV, /*Fluxion*/

    OP_SINH, OP_SINH_INV,
    OP_COSH, OP_COSH_INV,
    OP_TANH, OP_TANH_INV,

    /*Fluxion: two arguments, so past the unary range on purpose*/
    OP_GCD, OP_LCM, OP_NCR, OP_NPR,
    /*Fluxion: lim of the 1st child as the 2nd (the var) goes to the 3rd, same children as OP_DERIV*/
    OP_LIMIT,
    /*Fluxion: integral of the 1st child in the 2nd, from the 3rd to the 4th when those are there*/
    OP_INTEGRAL,
    /*Fluxion: after the identity masks' 32 bits on purpose, they're never in an identity. mod(a, b), min and max take two*/
    OP_MOD, OP_MIN, OP_MAX,
    /*one argument*/
    OP_CEIL, OP_ROUND, OP_SIGN, OP_CONJ, OP_RE, OP_IM, OP_ARG,
    /*Fluxion: an unknown function applied, f(u): the letter then u. the simplifier leaves it alone, given( makes them and puts values in*/
    OP_APPLY,

    AMOUNT_OPS
} OperatorType;

#define AMOUNT_SYMBOLS 32 /*Fluxion: 30 upstream, +inf, +dne*/

typedef enum {
    SYM_A = 'A',
    SYM_B, SYM_C, SYM_D, SYM_E, SYM_F,
    SYM_G, SYM_H, SYM_I, SYM_J, SYM_K,
    SYM_L, SYM_M, SYM_N, SYM_O, SYM_P,
    SYM_Q, SYM_R, SYM_S, SYM_T, SYM_U,
    SYM_V, SYM_W, SYM_X, SYM_Y, SYM_Z,

    SYM_IMAG,

    SYM_PI, SYM_EULER, SYM_THETA,
    SYM_INF, /*Fluxion: only where a limit goes, limit(f,X,inf)*/
    SYM_DNE, /*Fluxion: what a limit that doesn't exist comes to*/

    SYM_INVALID
} Symbol;

/*Shortcuts for NODE_OPERATOR*/
#define optype(e)       e->op.operator.type
#define isoptype(e, op) ((e)->type == NODE_OPERATOR && optype(e) == (op))
#define opbase(e)       e->op.operator.base

/*Fluxion: a rounded number, prints as a decimal*/
#define is_approx(e) ((e)->type == NODE_NUMBER && (e)->op.number.approx)

#define is_ast_int(e, val) ((e)->type == NODE_NUMBER && mp_rat_compare_value((e)->op.num, val, 1) == 0)

typedef struct _pcas_Node {

    NodeType type;
    /*For the linked list implementation*/
    struct _pcas_Node *next;

    union {
        /*NODE_NUMBER*/
        mp_rat num;

        /*Fluxion: q is num, approx = rounded so it prints as a decimal. read through is_approx*/
        struct {
            mp_rat q;
            bool approx;
        } number;

        /*NODE_SYMBOL*/
        Symbol symbol;

        /*NODE_OPERATOR*/
        struct {
            OperatorType type;

            /*The base node for the linked list*/
            struct _pcas_Node *base;

        } operator;
    } op;

} pcas_ast_t;

/*Wrapper functions for shorthand calling in functions*/
/*Expects null terminated string*/
mp_rat num_FromString(const char *str);
mp_rat num_FromInt(mp_small num);
mp_rat num_FromFraction(mp_small num, mp_small den);
mp_rat num_Copy(mp_rat other);
char *num_ToString(mp_rat num, mp_size precision);
void num_Cleanup(mp_rat num);

pcas_ast_t *ast_MakeNumber(mp_rat num);
pcas_ast_t *ast_MakeInt(mp_small n); /*Fluxion*/
pcas_ast_t *ast_MakeFraction(mp_small p, mp_small q); /*Fluxion: the number p/q*/
pcas_ast_t *ast_SplitFraction(pcas_ast_t *e); /*Fluxion: 3/4 as the DIV of 3 and 4, a new tree*/
bool ast_IsSplittable(pcas_ast_t *e); /*Fluxion: a plain fraction number, what ast_SplitFraction takes*/
void ast_Hash(pcas_ast_t *e, unsigned long *a, unsigned long *b); /*Fluxion: the tree as two numbers (they start at the seeds in *a and *b), together a 64 bit key on the PC and 32 on the CE*/
pcas_ast_t *ast_MakeApprox(mp_rat num); /*Fluxion: a rounded number*/
pcas_ast_t *ast_MakeSymbol(Symbol symbol);

/*Fluxion: declared multi-letter variables. ids from SYM_NAME0 up, names are capitals as the engine text has them*/
#define SYM_NAME0 128
#define SYM_NAMES_MAX 8
#define SYM_NAME_LEN 8
#define is_name_symbol(s) ((s) >= SYM_NAME0 && (s) < SYM_NAME0 + SYM_NAMES_MAX)
Symbol sym_declare(const char *name); /*SYM_INVALID when it's full or not 2 to 8 capitals*/
const char *sym_name(Symbol s); /*NULL if s isn't a declared name*/
unsigned sym_read_name(const char *text, unsigned avail, Symbol *s); /*longest declared name at the start, its length or 0*/
void sym_forget_names(void);
bool sym_is_variable(Symbol s); /*a letter, theta or a declared name*/
extern unsigned sym_epoch; /*Fluxion: bumped when the declared names change, caches that depend on them drop what they hold*/

pcas_ast_t *ast_Detach(pcas_ast_t *e); /*Fluxion: e's contents in a new node, e is left empty for replace_node(e, f(ast_Detach(e))) with no copy*/
pcas_ast_t *ast_MakeOperator(OperatorType type);
pcas_ast_t *ast_MakeUnary(OperatorType type, pcas_ast_t *operand);
pcas_ast_t *ast_MakeBinary(OperatorType type, pcas_ast_t *left, pcas_ast_t *right);

pcas_ast_t *ast_Copy(pcas_ast_t *e);
bool ast_Compare(pcas_ast_t *a, pcas_ast_t *b);

void ast_Cleanup(pcas_ast_t *e);
void ast_FreeNode(pcas_ast_t *e); /*Fluxion: just the node, a replace_node leaves its children to the other one*/

/*Functions dealing with the children of operator asts*/
pcas_error_t ast_ChildAppend(pcas_ast_t *parent, pcas_ast_t *child);
pcas_error_t ast_ChildInsert(pcas_ast_t *parent, pcas_ast_t *child, LSIZE index);

pcas_ast_t *ast_ChildGet(pcas_ast_t *parent, LSIZE index);
pcas_ast_t *ast_ChildGetLast(pcas_ast_t *parent);

/*returns -1 (unsigned) if not found*/
LSIZE ast_ChildIndexOf(pcas_ast_t *parent, pcas_ast_t *child);

/*
Returns the removed node, null if none
Currently, removeIndex() is much faster, so please
use that if possible.
*/
pcas_ast_t *ast_ChildRemove(pcas_ast_t *parent, pcas_ast_t *child);
pcas_ast_t *ast_ChildRemoveIndex(pcas_ast_t *parent, LSIZE index);

LSIZE ast_ChildLength(pcas_ast_t *parent);

#endif