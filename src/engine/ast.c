#include "ast.h"
#include "trace.h"

#include <string.h>

mp_rat num_FromString(const char *str) {
    mp_rat n = mp_rat_alloc();
    if(n == NULL) /*Fluxion: oom*/
        return NULL;
    mp_rat_init(n);
    mp_rat_read_decimal(n, RADIX, str);
    return n;
}

mp_rat num_FromInt(mp_small num) {
    mp_rat n = mp_rat_alloc();
    if(n == NULL) /*Fluxion: oom*/
        return NULL;
    mp_rat_init(n);
    mp_rat_set_value(n, num, 1);
    return n;
}

mp_rat num_FromFraction(mp_small num, mp_small den) {
    mp_rat n = mp_rat_alloc();
    if(n == NULL) /*Fluxion: oom*/
        return NULL;
    mp_rat_init(n);
    mp_rat_set_value(n, num, den);
    return n;
}

mp_rat num_Copy(mp_rat other) {
    mp_rat n = mp_rat_alloc();
    if(n == NULL) /*Fluxion: oom*/
        return NULL;
    if(mp_rat_init_copy(n, other) != MP_OK) { /*Fluxion: oom on a long number, init_copy leaves num.digits NULL*/
        mp_rat_free(n);
        return NULL;
    }
    return n;
}

char *num_ToString(mp_rat num, mp_size precision) {
    mp_result res;

    char *str;
    int len;

    if(mp_rat_is_integer(num)) {
        mp_rat_reduce(num);
        len = mp_int_string_len(&num->num, RADIX);
        str = pcas_malloc(len * sizeof(char));
        if(str == NULL)
            return NULL;
        if((res = mp_int_to_string(&num->num, RADIX, str, len)) != MP_OK) {
            free(str);
            return NULL;
        }
    } else {
        len = mp_rat_decimal_len(num, RADIX, precision);
        str = pcas_malloc(len * sizeof(char));
        if(str == NULL)
            return NULL;
        if((res = mp_rat_to_decimal(num, RADIX, precision, MP_ROUND_HALF_UP, str, len)) != MP_OK) {
            free(str);
            return NULL;
        }
    }

    return str;
}

void num_Cleanup(mp_rat num) {
    if(num != NULL)
        mp_rat_free(num);
}

/*Fluxion: spare nodes, see pcas_pool_t*/
static pcas_pool_t node_pool;

void ast_FreeNode(pcas_ast_t *e) {
    pcas_pool_free(&node_pool, e);
}

pcas_ast_t *ast_MakeNumber(mp_rat num) {
    pcas_ast_t *ret;

    TRACE("ast_MakeNumber");
    /*Fluxion: oom. a NULL num is read_num's buffer not fitting, imath itself hands out its spare*/
    if(num == NULL)
        return NULL;
    ret = pcas_pool_alloc(&node_pool, sizeof(pcas_ast_t));
    if(ret == NULL) { /*we own num either way*/
        num_Cleanup(num);
        return NULL;
    }
    ret->type = NODE_NUMBER;
    ret->next = NULL;

    ret->op.number.q = num;
    ret->op.number.approx = false;

    return ret;
}

/*Fluxion*/
pcas_ast_t *ast_MakeInt(mp_small n) {
    return ast_MakeNumber(num_FromInt(n));
}

pcas_ast_t *ast_MakeFraction(mp_small p, mp_small q) {
    return ast_MakeNumber(num_FromFraction(p, q));
}

bool ast_IsSplittable(pcas_ast_t *e) {
    return e->type == NODE_NUMBER && !is_approx(e) && !mp_rat_is_integer(e->op.num);
}

/*the DIV of a fraction number's top and bottom, NULL for anything else (or oom)*/
pcas_ast_t *ast_SplitFraction(pcas_ast_t *e) {
    pcas_ast_t *top, *bottom, *ret;

    if(!ast_IsSplittable(e))
        return NULL;
    top = ast_MakeNumber(num_FromInt(1));
    bottom = ast_MakeNumber(num_FromInt(1));
    if(top == NULL || bottom == NULL) {
        ast_Cleanup(top);
        ast_Cleanup(bottom);
        return NULL;
    }
    mp_rat_reduce(e->op.num);
    mp_int_copy(mp_rat_numer_ref(e->op.num), mp_rat_numer_ref(top->op.num));
    mp_int_copy(mp_rat_denom_ref(e->op.num), mp_rat_numer_ref(bottom->op.num));
    ret = ast_MakeBinary(OP_DIV, top, bottom);
    return ret;
}

/*one at a time style, shifts and adds only (a 32 bit multiply is a library call on the CE). a gets each word first thing, b scrambles it its own way*/
#define HASH_MIX(x) do { \
        unsigned long w_ = (unsigned long)(x); \
        *a += w_; *a += *a << 10; *a ^= *a >> 6; \
        *b ^= w_; *b += *b << 7; *b ^= *b >> 9; \
    } while(0)

static void hash_walk(pcas_ast_t *e, unsigned long *a, unsigned long *b) {
    pcas_ast_t *k;
    mp_size i;

    if(e == NULL) {
        HASH_MIX(0xFF);
        return;
    }
    HASH_MIX(e->type);
    if(e->type == NODE_SYMBOL) {
        HASH_MIX(e->op.symbol);
    } else if(e->type == NODE_NUMBER) {
        mp_int top = mp_rat_numer_ref(e->op.num), bottom = mp_rat_denom_ref(e->op.num);

        HASH_MIX(e->op.number.approx);
        HASH_MIX(MP_SIGN(top));
        for(i = 0; i < MP_USED(top); i++)
            HASH_MIX(MP_DIGITS(top)[i]);
        HASH_MIX(0xFE);
        for(i = 0; i < MP_USED(bottom); i++)
            HASH_MIX(MP_DIGITS(bottom)[i]);
    } else {
        HASH_MIX(optype(e));
        for(k = opbase(e); k != NULL; k = k->next)
            hash_walk(k, a, b);
        HASH_MIX(0xFD); /*where the children stop*/
    }
}
#undef HASH_MIX

/*shape and values in one walk, two hashes from the two seeds in *a and *b. a number counts as it is written (approx and all), 2/4 and 1/2 hash apart*/
void ast_Hash(pcas_ast_t *e, unsigned long *a, unsigned long *b) {
    hash_walk(e, a, b);
    *a += *a << 3; *a ^= *a >> 11; *a += *a << 15; /*the last word hasn't spread yet*/
    *b += *b << 3; *b ^= *b >> 11; *b += *b << 15;
}

pcas_ast_t *ast_MakeApprox(mp_rat num) {
    pcas_ast_t *ret = ast_MakeNumber(num);

    if(ret != NULL)
        ret->op.number.approx = true;
    return ret;
}

static char sym_names[SYM_NAMES_MAX][SYM_NAME_LEN + 1];
unsigned sym_epoch;

Symbol sym_declare(const char *name) {
    unsigned i, n = 0;

    while(name[n] >= 'A' && name[n] <= 'Z')
        n++;
    if(n < 2 || n > SYM_NAME_LEN || name[n] != '\0')
        return SYM_INVALID;
    for(i = 0; i < SYM_NAMES_MAX; i++) {
        if(sym_names[i][0] == '\0') {
            memcpy(sym_names[i], name, n + 1);
            sym_epoch++;
            return (Symbol)(SYM_NAME0 + i);
        }
        if(strcmp(sym_names[i], name) == 0)
            return (Symbol)(SYM_NAME0 + i);
    }
    return SYM_INVALID;
}

const char *sym_name(Symbol s) {
    return is_name_symbol(s) && sym_names[s - SYM_NAME0][0] != '\0' ? sym_names[s - SYM_NAME0] : NULL;
}

unsigned sym_read_name(const char *text, unsigned avail, Symbol *s) {
    unsigned i, best = 0;

    for(i = 0; i < SYM_NAMES_MAX; i++) {
        unsigned n = (unsigned)strlen(sym_names[i]);

        if(n > best && n <= avail && memcmp(text, sym_names[i], n) == 0) {
            best = n;
            *s = (Symbol)(SYM_NAME0 + i);
        }
    }
    return best;
}

void sym_forget_names(void) {
    memset(sym_names, 0, sizeof sym_names);
    sym_epoch++;
}

bool sym_is_variable(Symbol s) {
    return (s >= SYM_A && s <= SYM_Z) || s == SYM_THETA || sym_name(s) != NULL;
}

pcas_ast_t *ast_MakeSymbol(Symbol symbol) {
    pcas_ast_t *ret = pcas_pool_alloc(&node_pool, sizeof(pcas_ast_t));
    if(ret == NULL) /*Fluxion: oom*/
        return NULL;
    ret->type = NODE_SYMBOL;
    ret->next = NULL;

    ret->op.symbol = symbol;

    return ret;
}

pcas_ast_t *ast_MakeOperator(OperatorType type) {
    pcas_ast_t *ret = pcas_pool_alloc(&node_pool, sizeof(pcas_ast_t));
    if(ret == NULL) /*Fluxion: oom*/
        return NULL;
    ret->type = NODE_OPERATOR;
    ret->next = NULL;

    optype(ret) = type;
    opbase(ret) = NULL;

    return ret;
}

pcas_ast_t *ast_Detach(pcas_ast_t *e) {
    pcas_ast_t *ret;

    if(e == NULL) /*oom upstream, like ast_Copy*/
        return NULL;
    ret = pcas_pool_alloc(&node_pool, sizeof(pcas_ast_t));
    if(ret == NULL) /*oom, e is left as it was*/
        return NULL;
    ret->type = e->type;
    ret->next = NULL;
    ret->op = e->op;
    e->type = NODE_OPERATOR; /*empty, replace_node frees nothing of it*/
    optype(e) = OP_ADD;
    opbase(e) = NULL;
    return ret;
}

pcas_ast_t *ast_MakeUnary(OperatorType type, pcas_ast_t *operand) {
    pcas_ast_t *ret = ast_MakeOperator(type);
    if(ret == NULL) { /*Fluxion: oom, don't leak the operand*/
        ast_Cleanup(operand);
        return NULL;
    }
    ast_ChildAppend(ret, operand);
    return ret;
}

pcas_ast_t *ast_MakeBinary(OperatorType type, pcas_ast_t *left, pcas_ast_t *right) {
    pcas_ast_t *ret = ast_MakeOperator(type);
    if(ret == NULL) { /*Fluxion: oom*/
        ast_Cleanup(left);
        ast_Cleanup(right);
        return NULL;
    }
    ast_ChildAppend(ret, left);
    ast_ChildAppend(ret, right);
    return ret;
}

pcas_ast_t *ast_Copy(pcas_ast_t *e) {
    if(e == NULL)
        return NULL;
    TRACE("ast_Copy");

    switch(e->type) {
    case NODE_NUMBER: {
        pcas_ast_t *copy = ast_MakeNumber(num_Copy(e->op.num));

        if(copy != NULL)
            copy->op.number.approx = e->op.number.approx;
        return copy;
    }
    case NODE_SYMBOL:
        return ast_MakeSymbol(e->op.symbol);
    case NODE_OPERATOR: {
        pcas_ast_t *copy, *child, *tail = NULL;

        copy = ast_MakeOperator(optype(e));
        if(copy == NULL) /*Fluxion: oom, no point copying the children*/
            return NULL;

        for(child = opbase(e); child != NULL; child = child->next) {
            pcas_ast_t *c = ast_Copy(child);

            if(c == NULL) /*oom, copy comes up a child short*/
                continue;
            c->next = NULL;
            if(tail == NULL)
                opbase(copy) = c;
            else
                tail->next = c;
            tail = c;
        }

        return copy;
    }
    }

    return NULL;
}

static bool has_used(const unsigned *buffer, unsigned top, unsigned index) {
    unsigned i;

    for(i = 0; i < top; i++) {
        if(buffer[i] == index)
            return true;
    }

    return false;
}

bool ast_Compare(pcas_ast_t *a, pcas_ast_t *b) {
    if(a == b)
        return true;

    if(a == NULL || b == NULL) /*Fluxion: oom somewhere, one of them never got made*/
        return false;

    if(a->type != b->type)
        return false;

    switch(a->type) {
    case NODE_NUMBER:
        return mp_rat_compare(a->op.num, b->op.num) == 0;
    case NODE_SYMBOL:
        return a->op.symbol == b->op.symbol;
    case NODE_OPERATOR: {
        unsigned length;

        if(optype(a) != optype(b))
            return false;

        if((length = ast_ChildLength(a)) != ast_ChildLength(b))
            return false;

        /*Compare children that are not necessarily in order. O(n^2)*/
        if(optype(a) == OP_MULT || optype(a) == OP_ADD) {
            unsigned a_index, b_index;
            unsigned top = 0;

            bool had_match = true;

            /*Keep track if we have already matched a node to another node in the past*/
            unsigned *buffer = pcas_calloc(length, sizeof(unsigned));

            if(buffer == NULL) /*Fluxion: oom, the answer gets thrown away anyway*/
                return false;

            for(a_index = 0; a_index < length && had_match; a_index++) {

                pcas_ast_t *a_child = ast_ChildGet(a, a_index);
                had_match = false;

                for(b_index = 0; b_index < length; b_index++) {
                    pcas_ast_t *b_child;

                    if(!has_used(buffer, top, b_index)) {
                        b_child = ast_ChildGet(b, b_index);

                        if(ast_Compare(a_child, b_child)) {
                            had_match = true;
                            buffer[top++] = b_index;
                            break;
                        }
                    }
                }
            }

            free(buffer);

            return had_match;
        } else {
            unsigned i;

            for(i = 0; i < length; i++) {
                if(!ast_Compare(ast_ChildGet(a, i), ast_ChildGet(b, i)))
                    return false;
            }

            return true;
        }

    }
    }

    return false;
}

void ast_Cleanup(pcas_ast_t *e) {
    if(e == NULL)
        return;

    switch(e->type) {
    case NODE_NUMBER:
        num_Cleanup(e->op.num);
        break;
    case NODE_SYMBOL:
        break;
    case NODE_OPERATOR: {
        /*Free each node in the list*/
        pcas_ast_t *current = opbase(e);
        while(current != NULL) {
            pcas_ast_t *next = current->next;
            ast_Cleanup(current);
            current = next;
        }
        break;
    }
    }

    ast_FreeNode(e);
}

pcas_error_t ast_ChildAppend(pcas_ast_t *parent, pcas_ast_t *child) {
    pcas_ast_t *last;

    if(child == NULL) /*Fluxion: oom somewhere upstream, nothing to append*/
        return E_GENERIC;

    if(parent == NULL || parent->type != NODE_OPERATOR) /*Fluxion: NULL is oom upstream*/
        return E_AST_NOT_ALLOWED;

    last = ast_ChildGetLast(parent);

    if(last == NULL)
        opbase(parent) = child;
    else
        last->next = child;

    child->next = NULL;

    return E_SUCCESS;
}

pcas_ast_t *ast_ChildGet(pcas_ast_t *parent, LSIZE index) {
    LSIZE i;
    pcas_ast_t *current;

    if(parent == NULL || parent->type != NODE_OPERATOR) /*Fluxion: NULL is oom upstream*/
        return NULL;

    current = opbase(parent);

    for(i = 0; i <= index && current != NULL; i++) {
        if(i == index)
            return current;
        current = current->next;
    }

    return 0;
}

pcas_ast_t *ast_ChildGetLast(pcas_ast_t *parent) {
    if(parent == NULL || parent->type != NODE_OPERATOR) /*Fluxion: NULL is oom upstream*/
        return NULL;

    if(opbase(parent) == NULL) {
        return NULL;
    } else {
        pcas_ast_t *current;
        for(current = opbase(parent); current->next != NULL; current = current->next);
        return current;
    }

    return NULL;
}

pcas_error_t ast_ChildInsert(pcas_ast_t *parent, pcas_ast_t *child, LSIZE index) {
    LSIZE i;
    pcas_ast_t *current;

    if(child == NULL) /*Fluxion: oom*/
        return E_GENERIC;

    if(parent == NULL || parent->type != NODE_OPERATOR) /*Fluxion: NULL is oom upstream*/
        return E_AST_NOT_ALLOWED;

    if(index == 0) {
        if(opbase(parent) == NULL)
            opbase(parent) = child;
        else {
            child->next = opbase(parent);
            opbase(parent) = child;
        }

        return E_SUCCESS;
    }

    i = 1;
    current = opbase(parent);

    while(current != NULL) {

        if(i == index) {
            pcas_ast_t *temp = current->next;
            current->next = child;
            child->next = temp;

            return E_SUCCESS;
        }

        current = current->next;
        i++;
    }

    return E_AST_OUT_OF_BOUNDS;
}

pcas_ast_t *ast_ChildRemove(pcas_ast_t *parent, pcas_ast_t *child) {
    if(parent == NULL || parent->type != NODE_OPERATOR) /*Fluxion: NULL is oom upstream*/
        return NULL;
    return ast_ChildRemoveIndex(parent, ast_ChildIndexOf(parent, child));
}

LSIZE ast_ChildIndexOf(pcas_ast_t *parent, pcas_ast_t *child) {
    LSIZE i;
    pcas_ast_t *current;

    if(parent == NULL || parent->type != NODE_OPERATOR) /*Fluxion: NULL is oom upstream*/
        return -1;

    i = 0;

    for(current = opbase(parent); current != NULL; current = current->next) {
        if(current == child)
            return i;
        i++;
    }

    return -1;
}

pcas_ast_t *ast_ChildRemoveIndex(pcas_ast_t *parent, LSIZE index) {
    LSIZE i;
    pcas_ast_t *current;

    if(parent == NULL || parent->type != NODE_OPERATOR) /*Fluxion: NULL is oom upstream*/
        return NULL;

    if(index == 0) {
        pcas_ast_t *temp;

        if(opbase(parent) == NULL)
            return NULL;

        temp = opbase(parent);
        opbase(parent) = opbase(parent)->next;
        temp->next = NULL;
        return temp;
    }

    i = 1;
    current = opbase(parent);

    while(current != NULL) {

        if(i == index) {
            pcas_ast_t *temp = current->next;
            current->next = temp == NULL ? NULL : temp->next;
            if(temp != NULL)
                temp->next = NULL;
            return temp;
        }

        current = current->next;
        i++;
    }

    return NULL;
}

LSIZE ast_ChildLength(pcas_ast_t *parent) {
    LSIZE i;
    pcas_ast_t *current;

    if(parent == NULL || parent->type != NODE_OPERATOR) /*Fluxion: NULL is oom upstream*/
        return 0;

    i = 0;
    for(current = opbase(parent); current != NULL; current = current->next)
        i++;

    return i;
}