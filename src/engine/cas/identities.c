#include "identities.h"

/*For calloc*/
#include <stdlib.h>
/*For strlen*/
#include <string.h>

#include "cas.h"
#include "../dbg.h"

/*
    IDENTITY RULES:
    N is reserved for integers.

    I and J are reserved for real numbers.

    Fluxion: R is a number above 0, or pi, e and those to a number's power
*/
pcas_id_t id_general[ID_NUM_GENERAL] = {
    /*logb(value, base)*/

    /*This identity is hardcoded in eval.c so that it executes before
    the power node is evaluated with two numerical values*/
    /*{"logb(X^D,B", "Dlogb(X,B"}*/

    {"logb(X,B)+logb(Y,B)+C", "logb(XY,B)+C"},
    {"logb(X,B)_logb(Y,B)+C", "logb(X/Y,B)+C"},

    {"A^(Clogb(B,A", "B^C"},
    {"logb(A,A", "1"},

    {"(ArootB)^A", "B"}, /*Todo ignores negatives*/
    {"Aroot(B^A)", "B"},

    {"sin(asin(X", "X"},
    {"cos(acos(X", "X"},
    {"tan(atan(X", "X"},

    {"sinh(asinh(X", "X"},
    {"asinh(sinh(X", "X"},
    {"cosh(acosh(X", "X"},
    {"tanh(atanh(X", "X"},
    {"atanh(tanh(X", "X"}
};

pcas_id_t id_trig_identities[ID_NUM_TRIG_IDENTITIES] = {
    {"sin(pi/2_X+C", "cos(X+C"},
    {"cos(pi/2_X+C", "sin(X+C"},

    {"sin(C+2piN", "sin(C"},
    {"sin(C+2pi", "sin(C"},
    {"cos(C+2piN", "cos(C"},
    {"cos(C+2pi", "cos(C"},
    {"tan(C+piN", "tan(C"},
    {"tan(C+pi", "tan(C"},

    {"sin(-C", "-sin(C"},
    {"cos(-C", "cos(C"},
    {"tan(-C", "-tan(C"},
    {"sec(-C", "sec(C"}, /*Fluxion: sec csc cot*/
    {"csc(-C", "-csc(C"},
    {"cot(-C", "-cot(C"},

    /*Double angle identities*/
    {"2Csin(X)cos(X", "Csin(2X"},
    {"cos(X)^2_sin(X)^2+C", "cos(2X)+C"},
    {"2cos(X)^2_1+C", "cos(2X)+C"},
    {"1_2sin(X)^2+C", "cos(2X)+C"},

    {"sin(X)^2+cos(X)^2+C", "1+C"},
    /*Fluxion: no number in front (A+Atan(X)^2), a repeated A doesn't have to match itself*/
    {"1+tan(X)^2+C", "sec(X)^2+C"},
    {"1+cot(X)^2+C", "csc(X)^2+C"},
    {"sec(X)^2_tan(X)^2+C", "1+C"},
    {"csc(X)^2_cot(X)^2+C", "1+C"},

    /*tan identities*/
    {"Asin(X)/(Bcos(X", "Atan(X)/B"},
    {"Acos(X)/(Bsin(X", "A/(Btan(X"},
    {"Atan(X)cos(X", "Asin(X"},
    {"Asin(X)/(Btan(X", "Acos(X)/B"},

    /*Fluxion: the reciprocals against their own function, sec(x)cos(x) is 1*/
    {"Asec(X)cos(X", "A"},
    {"Acsc(X)sin(X", "A"},
    {"Acot(X)tan(X", "A"},

    {"cos(asin(X", "sqrt(1_X^2"},
    {"cos(atan(X", "1/sqrt(1+X^2"},
    {"sin(acos(X", "sqrt(1_X^2"},
    {"sin(atan(X", "X/sqrt(1+X^2"},
    {"tan(acos(X", "sqrt(1_X^2)/X"},
    {"tan(asin(X", "X/(sqrt(1_X^2"},

    /*Fluxion: a double angle of an inverse, what a trig substitution leaves in an answer*/
    {"cos(2asin(X", "1_2X^2"},
    {"sin(2asin(X", "2Xsqrt(1_X^2"},
    {"cos(2acos(X", "2X^2_1"},
    {"sin(2acos(X", "2Xsqrt(1_X^2"},
    {"cos(2atan(X", "(1_X^2)/(1+X^2"},
    {"sin(2atan(X", "2X/(1+X^2"}
};

pcas_id_t id_trig_constants[ID_NUM_TRIG_CONSTANTS] = {
    {"sin(0", "0"},
    {"sin(pi/6", "1/2"},
    {"sin(pi/4", "sqrt(2)/2"},
    {"sin(pi/8", "sqrt(2_sqrt(2))/2"},
    {"cos(pi/8", "sqrt(2+sqrt(2))/2"},
    {"sin(3pi/8", "sqrt(2+sqrt(2))/2"},
    {"cos(3pi/8", "sqrt(2_sqrt(2))/2"},
    {"sin(pi/3", "sqrt(3)/2"},
    {"sin(pi/2", "1"},
    {"sin(2pi/3", "sqrt(3)/2"},
    {"sin(3pi/4", "sqrt(2)/2"},
    {"sin(5pi/6", "1/2"},
    {"sin(pi", "0"},
    {"sin(7pi/6", "-1/2"},
    {"sin(5pi/4", "-sqrt(2)/2"},
    {"sin(4pi/3", "-sqrt(3)/2"},
    {"sin(3pi/2", "-1"},
    {"sin(5pi/3", "-sqrt(3)/2"},
    {"sin(7pi/4", "-sqrt(2)/2"},
    {"sin(11pi/6", "-1/2"},

    {"cos(0", "1"},
    {"cos(pi/6", "sqrt(3)/2"},
    {"cos(pi/4", "sqrt(2)/2"},
    {"cos(pi/3", "1/2"},
    {"cos(pi/2", "0"},
    {"cos(2pi/3", "-1/2"},
    {"cos(3pi/4", "-sqrt(2)/2"},
    {"cos(5pi/6", "-sqrt(3)/2"},
    {"cos(pi", "-1"},
    {"cos(7pi/6", "-sqrt(3)/2"},
    {"cos(5pi/4", "-sqrt(2)/2"},
    {"cos(4pi/3", "-1/2"},
    {"cos(3pi/2", "0"},
    {"cos(5pi/3", "1/2"},
    {"cos(7pi/4", "sqrt(2)/2"},
    {"cos(11pi/6", "sqrt(3)/2"},

    {"tan(0", "0"},
    {"tan(pi/6", "sqrt(3)/3"},
    {"tan(pi/4", "1"},
    {"tan(pi/3", "sqrt(3)"},
    {"tan(pi/8", "sqrt(2)_1"},
    {"tan(3pi/8", "sqrt(2)+1"},
    {"sin(pi/10", "(sqrt(5)_1)/4"},
    {"cos(pi/5", "(sqrt(5)+1)/4"},
    /*Fluxion: cot sec csc, all the way round the circle (a pole has no row)*/
    {"cot(pi/4", "1"},
    {"cot(pi/6", "sqrt(3)"},
    {"cot(pi/3", "sqrt(3)/3"},
    {"sec(0", "1"},
    {"sec(pi/3", "2"},
    {"csc(pi/2", "1"},
    {"csc(pi/6", "2"},
    {"cot(pi/2", "0"},
    {"cot(2pi/3", "-sqrt(3)/3"},
    {"cot(3pi/4", "-1"},
    {"cot(5pi/6", "-sqrt(3"},
    {"sec(pi/4", "sqrt(2)"},
    {"sec(pi/6", "2sqrt(3)/3"},
    {"sec(2pi/3", "-2"},
    {"sec(3pi/4", "-sqrt(2"},
    {"sec(5pi/6", "-2sqrt(3)/3"},
    {"sec(pi", "-1"},
    {"sec(7pi/6", "-2sqrt(3)/3"},
    {"sec(5pi/4", "-sqrt(2"},
    {"sec(4pi/3", "-2"},
    {"sec(5pi/3", "2"},
    {"sec(7pi/4", "sqrt(2"},
    {"sec(11pi/6", "2sqrt(3)/3"},
    {"csc(pi/4", "sqrt(2)"},
    {"csc(pi/3", "2sqrt(3)/3"},
    {"csc(2pi/3", "2sqrt(3)/3"},
    {"csc(3pi/4", "sqrt(2"},
    {"csc(5pi/6", "2"},
    {"csc(7pi/6", "-2"},
    {"csc(5pi/4", "-sqrt(2"},
    {"csc(4pi/3", "-2sqrt(3)/3"},
    {"csc(3pi/2", "-1"},
    {"csc(5pi/3", "-2sqrt(3)/3"},
    {"csc(7pi/4", "-sqrt(2"},
    {"csc(11pi/6", "-2"},
    /*{"tan(pi/2", "inf"},*/
    {"tan(2pi/3", "-sqrt(3"},
    {"tan(3pi/4", "-1"},
    {"tan(5pi/6", "-sqrt(3)/3"},
    {"tan(pi", "0"}
};

pcas_id_t id_trig_inv_constants[ID_NUM_TRIG_INV_CONSTANTS] = {
    {"asin(-1", "-pi/2"},
    {"asin(-sqrt(3)/2", "-pi/3"},
    {"asin(-1/2^(1/2", "-pi/4"},
    {"asin(-1/2", "-pi/6"},
    {"asin(0", "0"},
    {"asin(1/2", "pi/6"},
    {"asin(1/2^(1/2)", "pi/4"},
    {"asin(sqrt(3)/2", "pi/3"},
    {"asin(1", "pi/2"},

    {"acos(-1", "pi"},
    {"acos(-sqrt(3)/2", "5pi/6"},
    {"acos(-1/2^(1/2)", "3pi/4"},
    {"acos(-1/2", "2pi/3"},
    {"acos(0", "pi/2"},
    {"acos(1/2", "pi/3"},
    {"acos(1/2^(1/2)", "pi/4"},
    {"acos(sqrt(3)/2", "pi/6"},
    {"acos(1", "0"},

    {"atan(-sqrt(3", "-pi/3"},
    {"atan(-1", "-pi/4"},
    {"atan(-1/sqrt(3", "-pi/6"},
    {"atan(0", "0"},
    {"atan(1/sqrt(3", "pi/6"},
    {"atan(1", "pi/4"},
    {"atan(sqrt(3", "pi/3"},

    /*Fluxion: the half angle of ln(-1+i) lands on pi/8 and 3pi/8. 1/(sqrt(2)-1) is how 3pi/8 comes out of there*/
    {"atan(1+sqrt(2", "3pi/8"},
    {"atan(-1+sqrt(2", "pi/8"},
    {"atan(1/(-1+sqrt(2", "3pi/8"},
    {"atan(-1_sqrt(2", "-3pi/8"},
    {"atan(1_sqrt(2", "-pi/8"},
    {"atan(-1/(-1+sqrt(2", "-3pi/8"}
};

pcas_id_t id_hyperbolic[ID_NUM_HYPERBOLIC] = {
    {"cosh(X)_sinh(X)", "e^(-X"},
    {"sinh(X)/cosh(X", "tanh(X"},
    {"cosh(X)^2_sinh(X)^2+C", "1+C"},
    {"sinh(X)^2_cosh(X)^2+C", "-1+C"}, /*Fluxion: the derivative of coth, over sinh^2*/
    {"sinh(X)^2+1+C", "cosh(X)^2+C"}, /*Fluxion: arclength of cosh, sqrt(1+sinh(x)^2)*/
    /*Fluxion: the values at 0, the catalog always said these worked*/
    {"sinh(0", "0"},
    {"cosh(0", "1"},
    {"tanh(0", "0"},
    {"asinh(0", "0"},
    {"acosh(1", "0"},
    {"atanh(0", "0"},
};

pcas_id_t id_complex[ID_NUM_COMPLEX] = {
    {"(-R)^(X/Y)", "e^(ipiX/Y)R^(X/Y"}, /*Fluxion: was any A, sqrt(-(2+2isqrt(3))) came out the other root*/
    {"1/i", "-i"},
    {"ln(-1", "ipi"}, /*Fluxion: csolve gave e^x = -1 as ln(-1)*/
    {"e^(I+Ji", "e^I(cos(J)+isin(J"},
    {"(I+Ji)^X", "e^(Xln(I+Ji"},
    {"X^(I+Ji", "e^((I+Ji)ln(X"},
    {"abs(I+Ji", "sqrt(I^2+J^2"},
    {"atan(X/0", "pi/2"}, /*Lol is this cheating?*/
    {"ln(R+Ji", "ln(abs(R+Ji))+iatan(J/R)"}, /*Fluxion: atan(J/I) was off by pi for I < 0, sqrt(-2+2isqrt(3)) came out sqrt(3)-i*/
    {"ln(I+Ji", "ln(sqrt(I^2+J^2))+2iatan(J/(sqrt(I^2+J^2)+I))"}, /*Fluxion: half angle, any I*/
    {"logb(X,I+Ji", "ln(X)/ln(I+Ji"},
    {"sin(I+Ji", "sin(I)cosh(J)+icos(I)sinh(J"},
    {"cos(I+Ji", "cos(I)cosh(J)_isin(I)sinh(J)"},
    {"tan(I+Ji", "sin(I+Ji)/cos(I+Ji"}
};

typedef pcas_ast_t** Dictionary;

#define dict_Get(dict, ast_symbol) 	dict[(ast_symbol)->op.symbol - 'A']

void dict_Copy(Dictionary dest, Dictionary source) {
    unsigned i;
    for(i = 0; i < AMOUNT_SYMBOLS; i++) {
        if(source[i] != NULL)
            dest[i] = ast_Copy(source[i]);
        else
            dest[i] = NULL;
    }
}

void dict_Write(Dictionary dest, Dictionary source) {
    memcpy(dest, source, AMOUNT_SYMBOLS * sizeof(pcas_ast_t*));
}

void dict_Cleanup(Dictionary dict) {
    unsigned i;
    for(i = 0; i < AMOUNT_SYMBOLS; i++) {
        if(dict[i] != NULL)
            ast_Cleanup(dict[i]);
        dict[i] = NULL;
    }
}

/*Simplifies 2N, 4 to N, 2 to correctly set N*/
bool divide_numerical_constants(pcas_ast_t *id, pcas_ast_t *e) {
    pcas_ast_t *child;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(id == NULL || e == NULL) /*Fluxion: oom*/
        return false;

    if(!isoptype(id, OP_MULT))
        return false;

    if(is_ast_int(e, 0))
        return false;

    for(child = ast_ChildGet(id, 0); child != NULL; child = child->next) {
        if(child->type == NODE_NUMBER) {
            replace_node(e, ast_MakeBinary(OP_DIV, ast_Detach(e), ast_Copy(child)));
            replace_node(id, ast_MakeBinary(OP_DIV, ast_Detach(id), ast_Copy(child)));

            simplify(e, SIMP_COMMUTATIVE | SIMP_EVAL);
            simplify(id, SIMP_COMMUTATIVE | SIMP_EVAL);

            return true;
        }
    }

    return false;
}

/*Fills in id->to with discovered values from dictionary */
void fill(pcas_ast_t *to, Dictionary dict) {

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return;

    if(to == NULL) /*Fluxion: oom*/
        return;

    if(to->type == NODE_SYMBOL) {
        if(dict_Get(dict, to) != NULL)
            replace_node(to, ast_Copy(dict_Get(dict, to)));
    } else if(to->type == NODE_OPERATOR) {
        pcas_ast_t *child;
        for(child = ast_ChildGet(to, 0); child != NULL; child = child->next) {
            fill(child, dict);
        }
    }

}

/*Fluxion: the reserved letter rules, for both kinds of match below*/
static bool letter_fits(Symbol s, pcas_ast_t *e) {
    if(e == NULL) /*oom placeholder*/
        return false;
    if(s == 'N') /*Only integers allowed*/
        return e->type == NODE_NUMBER && mp_rat_is_integer(e->op.num);
    if(s == 'I' || s == 'J') /*We assume something is real if it does not have an imaginary node. This could be wrong.*/
        return !has_imaginary_node(e);
    if(s == 'R')
        return known_positive(e);
    return true;
}

/*Fluxion: e, a child of it or a grandchild is an operator of type t (a fraction number counts for a DIV, matches() splits it)*/
static bool kind_under(pcas_ast_t *e, OperatorType t, int depth) {
    pcas_ast_t *k;

    if(isoptype(e, t) || (t == OP_DIV && ast_IsSplittable(e)))
        return true;
    if(depth > 0 && e->type == NODE_OPERATOR)
        for(k = opbase(e); k != NULL; k = k->next)
            if(kind_under(k, t, depth - 1))
                return true;
    return false;
}

/*Fluxion: a function or power in the pattern only matches its own kind, so none near the top of e means no match, checked before the copies*/
static bool kinds_fit(pcas_ast_t *id, pcas_ast_t *e) {
    pcas_ast_t *c;

    for(c = opbase(id); c != NULL; c = c->next)
        if(c->type == NODE_OPERATOR && !is_op_commutative(optype(c)) && !kind_under(e, optype(c), 2))
            return false;
    return true;
}

bool matches(pcas_ast_t *id, pcas_ast_t *e, Dictionary dict) {

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    /*Fluxion: a/b in an identity takes the top and the bottom of a fraction number, 1/2 is the 1 and the 2*/
    if(isoptype(id, OP_DIV) && e->type == NODE_NUMBER) {
        pcas_ast_t *split = ast_SplitFraction(e);
        bool result;

        if(split == NULL)
            return false;
        result = matches(id, split, dict);
        ast_Cleanup(split);
        return result;
    }

    if(id->type == NODE_SYMBOL && id->op.symbol < SYM_IMAG) {
        if(!letter_fits(id->op.symbol, e))
            return false;

        /*Check if dictionary does not yet have value*/
        if(dict_Get(dict, id) == NULL) {
            /*No value exists in dictionary, this node claims it*/
            dict_Get(dict, id) = ast_Copy(e);
            return true;
        } else {
            /*Value already exists, we only match if we are the same*/
            return ast_Compare(dict_Get(dict, id), e);
        }
    } else if(id->type == NODE_OPERATOR) {
        /*Make a copy of the dictionary in case the children do not match
        We do not fill the dictionary with bad values*/
        pcas_ast_t *dict_copy[AMOUNT_SYMBOLS];

        /*Fluxion: wrong kind of node is nearly every call, no dict copy for it*/
        if(!is_op_commutative(optype(id)) && (e->type != NODE_OPERATOR || optype(e) != optype(id) || ast_ChildLength(e) != ast_ChildLength(id)))
            return false;

        /*Fluxion: the same child counts the copies below end up checking, a sum has no numbers divided out first. a lone letter takes whatever is left*/
        if(optype(id) == OP_ADD) {
            unsigned want = ast_ChildLength(id), have = isoptype(e, OP_ADD) ? ast_ChildLength(e) : 1;
            bool lone = false;
            pcas_ast_t *c;

            for(c = ast_ChildGet(id, 0); c != NULL && !lone; c = c->next)
                lone = c->type == NODE_SYMBOL && c->op.symbol < SYM_IMAG && c->op.symbol != 'N';
            if(lone)
                want--;
            if(want > have || (!lone && want != have))
                return false;
        }
        if(is_op_commutative(optype(id)) && !kinds_fit(id, e))
            return false;

        dict_Copy(dict_copy, dict);

        if(is_op_commutative(optype(id))) {
            /*Order does not matter*/
            unsigned i, j;
            bool matched, combined = false, *matched_e_children, *matched_id_children;
            char combined_character = '\0';

            pcas_ast_t *id_copy, *e_copy;

            id_copy = ast_Copy(id);
            e_copy = ast_Copy(e);

            if(id_copy == NULL || e_copy == NULL) { /*Fluxion: oom*/
                dict_Cleanup(dict_copy);
                ast_Cleanup(id_copy);
                ast_Cleanup(e_copy);
                return false;
            }

            /*Divide numerical constants from each side.*/
            while(divide_numerical_constants(id_copy, e_copy));

            /*Id had numerical coefficients that e did not have.*/
            if(isoptype(e_copy, OP_DIV)) {
                dict_Cleanup(dict_copy);
                ast_Cleanup(id_copy);
                ast_Cleanup(e_copy);
                return false;
            }

            /*Make e_copy an addition or multiplication node with one child so the algorithm below works.*/
            if(!isoptype(e_copy, optype(id)))
                replace_node(e_copy, ast_MakeUnary(id->op.operator.type, ast_Detach(e_copy)));

            if(!isoptype(id_copy, optype(id)))
                replace_node(id_copy, ast_MakeUnary(id->op.operator.type, ast_Detach(id_copy)));

            /*Remove the symbol. Do not simplify commutative. id_copy may be a node with one child.*/
            for(i = 0; i < ast_ChildLength(id_copy); i++) {
                pcas_ast_t *child = ast_ChildGet(id_copy, i);

                if(child->type == NODE_SYMBOL && child->op.symbol < SYM_IMAG && child->op.symbol != 'N') {
                    combined = true;
                    combined_character = child->op.symbol;

                    ast_Cleanup(ast_ChildRemoveIndex(id_copy, i));

                    if(isoptype(id, OP_ADD))
                        dict_copy[combined_character - 'A'] = ast_MakeNumber(num_FromInt(0));
                    else /*OP_MULT*/
                        dict_copy[combined_character - 'A'] = ast_MakeNumber(num_FromInt(1));

                    break;
                }
            }

            /*At this point, id_copy and e_copy are both the same either addition
            or multiplication nodes and we can continue normally*/

            /*We know they will not match if id has more elements than e*/
            if(ast_ChildLength(id_copy) > ast_ChildLength(e_copy)) {
                dict_Cleanup(dict_copy);
                ast_Cleanup(id_copy);
                ast_Cleanup(e_copy);
                return false;
            }

            /*We know we are comparing constants, they need to be same size. */
            if(!combined && ast_ChildLength(id_copy) != ast_ChildLength(e_copy)) {
                dict_Cleanup(dict_copy);
                ast_Cleanup(id_copy);
                ast_Cleanup(e_copy);
                return false;
            }

            /*Loop through all children and match them and record which children got matched.*/

            matched_e_children = pcas_calloc(ast_ChildLength(e_copy), sizeof(bool));
            matched_id_children = pcas_calloc(ast_ChildLength(id_copy), sizeof(bool));
            if(matched_e_children == NULL || matched_id_children == NULL) { /*Fluxion: oom*/
                free(matched_e_children);
                free(matched_id_children);
                dict_Cleanup(dict_copy);
                ast_Cleanup(id_copy);
                ast_Cleanup(e_copy);
                return false;
            }

            do {
                matched = false;

                for(i = 0; i < ast_ChildLength(e_copy); i++) {
                    pcas_ast_t *e_child = ast_ChildGet(e_copy, i);

                    if(matched_e_children[i])
                        continue;

                    for(j = 0; j < ast_ChildLength(id_copy); j++) {
                        pcas_ast_t *dict_copy_copy[AMOUNT_SYMBOLS];
                        pcas_ast_t *id_child = ast_ChildGet(id_copy, j);

                        dict_Copy(dict_copy_copy, dict_copy);

                        if(!matched_id_children[j]) {

                            if(matches(id_child, e_child, dict_copy_copy)) {
                                matched_e_children[i] = true;
                                matched_id_children[j] = true;
                                matched = true;

                                dict_Cleanup(dict_copy);
                                dict_Write(dict_copy, dict_copy_copy);

                                break;
                            }
                        }

                        dict_Cleanup(dict_copy_copy);

                    }

                    if(matched)
                        break;

                }

            } while(matched);

            /*Check if we have matched every id child. We don't have to match
            every e child due to commutative nature.*/
            matched = true;
            for(i = 0; i < ast_ChildLength(id_copy); i++)
                matched &= matched_id_children[i];

            /*Make the grouped variable set equal to the nodes not included matched_e_children*/
            if(matched && combined) {
                pcas_ast_t *c;

                c = ast_MakeOperator(id->op.operator.type);

                for(i = 0; i < ast_ChildLength(e_copy); i++) {
                    pcas_ast_t *child = ast_ChildGet(e_copy, i);

                    if(!matched_e_children[i])
                        ast_ChildAppend(c, ast_Copy(child));
                }

                if(ast_ChildLength(c) > 0) {
                    /*If child length is 1, fix it*/
                    simplify(c, SIMP_COMMUTATIVE);

                    /*If the combined parts need to be real and they are or if they don't need to be real*/
                    if(letter_fits(combined_character, c)) { /*Fluxion: was the I J check alone*/
                        /*Cleanup and overwrite dummy placeholder*/
                        ast_Cleanup(dict_copy[combined_character - 'A']);
                        dict_copy[combined_character - 'A'] = c;
                    } else {
                        matched = false;
                        ast_Cleanup(c);
                    }

                } else {
                    matched = letter_fits(combined_character, dict_copy[combined_character - 'A']); /*Fluxion: placeholder 0 isn't an R*/
                    ast_Cleanup(c);
                }
            }

            free(matched_e_children);
            free(matched_id_children);

            ast_Cleanup(e_copy);
            ast_Cleanup(id_copy);

            if(matched) {
                dict_Cleanup(dict);
                dict_Write(dict, dict_copy);
            } else {
                dict_Cleanup(dict_copy);
            }

            return matched;

        } else {
            /*Order and length do matter*/
            int i;

            /*Reverse loop to better guess variables for derivative nodes*/
            for(i = ast_ChildLength(e) - 1; i >= 0; i--) {
                pcas_ast_t *e_child = ast_ChildGet(e, i);
                pcas_ast_t *id_child = ast_ChildGet(id, i);
                if(!matches(id_child, e_child, dict_copy)) {
                    dict_Cleanup(dict_copy);
                    return false;
                }
            }

            /*All children are matching. Write the copy to the actual dict*/
            dict_Cleanup(dict);
            dict_Write(dict, dict_copy);
            return true;
        }

    }

    /*Compare numbers or pi, e constants */
    return ast_Compare(e, id);
}

/*
    Requires that constants are already evaluated.
*/
bool id_Execute(pcas_ast_t *e, pcas_id_t *id, bool recursive) {
    pcas_ast_t *child;
    pcas_ast_t *dict[AMOUNT_SYMBOLS] = {0};
    bool changed = false, matched;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(id->from == NULL || id->to == NULL) {
        if(!id_Load(id)) {
            LOG(("Could not parse identity. from=%s to=%s", id->from_text, id->to_text));
            return false;
        }
    }

    matched = matches(id->from, e, dict);
    TRACE_RULE(id->from_text, matched);
    if(matched) {
        pcas_ast_t *to = ast_Copy(id->to);

        fill(to, dict);

        replace_node(e, to);

        /*LOG(("Matched identity from=%s to=%s", id->from_text, id->to_text));*/

        changed = true;
        dict_Cleanup(dict); /*Fluxion: a failed match leaves it empty*/
    }

    if(recursive && e->type == NODE_OPERATOR) {
        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
            changed |= id_Execute(child, id, recursive);
    }

    return changed;
}

bool id_Load(pcas_id_t *id) {
    pcas_error_t err;

    id->from = parse((const uint8_t*)id->from_text, strlen(id->from_text), str_table, &err);

    if(err != E_SUCCESS)
        return false;

    id->to = parse((const uint8_t*)id->to_text, strlen(id->to_text), str_table, &err);

    if(err != E_SUCCESS)
        return false;

    if(id->from != NULL && id->to != NULL) {
        /*Assumes that from and to are already simplified. This just puts it into a form we can compare*/
        simplify(id->from, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_EVAL);
        simplify(id->to, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_EVAL);
        id->funcs = func_mask(id->from);
        id->funcs_known = true;
        return true;
    }

    return false;
}

void id_Unload(pcas_id_t *id) {
    if(id->from != NULL)
        ast_Cleanup(id->from);
    id->from = NULL;

    if(id->to != NULL)
        ast_Cleanup(id->to);
    id->to = NULL;
}

/*Fluxion: a long is 32 bits on the CE and OP_NPR is bit 31. one more op before it and this won't build, anywhere*/
typedef char func_mask_fits[OP_NPR < 32 ? 1 : -1];

/*Fluxion: bit per function operator (log, deriv and the unary functions) in e.
matching is exact for these (see matches()), so an identity whose from has a
function that e doesn't can never match. Add/mult/div/pow/root are left out:
commutative patterns can match nodes of another type. bit 0 is pi, so sin(pi/6) type identities skip a tree without it, bit 1 is i*/
#define MASK_PI 1UL
#define MASK_IMAG 2UL
typedef char mask_pi_is_free[OP_ADD == 0 && OP_MULT == 1 ? 1 : -1];

unsigned long func_mask(pcas_ast_t *e) {
    unsigned long mask = 0;
    pcas_ast_t *child;

    if(e->type == NODE_SYMBOL)
        return e->op.symbol == SYM_PI ? MASK_PI : e->op.symbol == SYM_IMAG ? MASK_IMAG : 0;
    if(e->type != NODE_OPERATOR)
        return 0;

    if(optype(e) == OP_LOG || optype(e) == OP_DERIV || is_op_unary(optype(e))
       || (optype(e) >= OP_GCD && optype(e) <= OP_NPR)) /*Fluxion: matched exactly too, they come after the unary range*/
        mask |= 1UL << optype(e);

    for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
        mask |= func_mask(child);

    return mask;
}

/*Fluxion: function names in str_table syntax and the operator each becomes.
longest match first at each position, like the parser, so "asin(" isn't read as "sin(".*/
/*gay-echo-(slowed+reverb).flac*/
static const struct { const char *text; OperatorType op; } text_funcs[] = {
    {"asinh(", OP_SINH_INV}, {"acosh(", OP_COSH_INV}, {"atanh(", OP_TANH_INV},
    {"deriv(", OP_DERIV},
    {"logb(", OP_LOG},
    {"asin(", OP_SIN_INV}, {"acos(", OP_COS_INV}, {"atan(", OP_TAN_INV},
    {"acot(", OP_COT_INV}, {"asec(", OP_SEC_INV}, {"acsc(", OP_CSC_INV}, /*Fluxion*/
    {"sinh(", OP_SINH}, {"cosh(", OP_COSH}, {"tanh(", OP_TANH},
    {"sin(", OP_SIN}, {"cos(", OP_COS}, {"tan(", OP_TAN},
    {"cot(", OP_COT}, {"sec(", OP_SEC}, {"csc(", OP_CSC},
    {"gcd(", OP_GCD}, {"lcm(", OP_LCM}, {"nCr(", OP_NCR}, {"nPr(", OP_NPR},
    {"log(", OP_LOG}, {"int(", OP_INT}, {"abs(", OP_ABS},
    {"ln(", OP_LOG},
    {"!", OP_FACTORIAL}
};

unsigned long text_func_mask(const char *text) {
    unsigned long mask = 0;
    unsigned i;

    while(*text != '\0') {
        bool found = false;

        for(i = 0; i < sizeof(text_funcs) / sizeof(text_funcs[0]); i++) {
            size_t len = strlen(text_funcs[i].text);
            if(strncmp(text, text_funcs[i].text, len) == 0) {
                mask |= 1UL << text_funcs[i].op;
                text += len;
                found = true;
                break;
            }
        }

        if(!found) {
            if(text[0] == 'p' && text[1] == 'i') {
                mask |= MASK_PI;
                text++; /*its i isn't the imaginary one*/
            } else if(text[0] == 'i') {
                mask |= MASK_IMAG;
            }
            text++;
        }
    }

    return mask;
}

/*Fluxion: trees a table already went through with nothing to apply, most table runs in the test rows are on a tree that table saw before*/
#ifndef TABLE_MEMO
#ifdef __TICE__
#define TABLE_MEMO 128 /*1 KB of the CE's static memory, 32 bit longs*/
#else
#define TABLE_MEMO 4096 /*64 KB on a 64 bit long, 20% off the whole test file (256 slots: 5%)*/
#endif
#endif
static struct { unsigned long one, two; } table_memo[TABLE_MEMO];
static unsigned table_memo_epoch;

bool id_ExecuteTable(pcas_ast_t *e, pcas_id_t *table, unsigned table_len, bool recursive) {
    unsigned i, slot;
    bool changed = false;
    unsigned long have, one, two;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    /*Fluxion: upstream re-simplified after every identity, even ones that didn't
    match (2X+X+X*X took ~15 s on the calculator, oof). for efficiency, simplify once up front,
    then only after a change*/
    /*e-ffish-in-sea, where else would it be??!!?!?!!?!???!*/
    simplify(e, SIMP_COMMUTATIVE | SIMP_EVAL);

    if(table_memo_epoch != sym_epoch) { /*declared names changed, which symbols count as variables*/
        memset(table_memo, 0, sizeof table_memo);
        table_memo_epoch = sym_epoch;
    }
    one = ast_Hash(e, 2166136261UL) ^ ((unsigned long)(size_t)table * 2654435761UL);
    two = (ast_Hash(e, 0x9747b28cUL) + recursive) | 1; /*never 0, that's an empty slot*/
    slot = (unsigned)((one ^ (two >> 7)) % TABLE_MEMO);
    if(table_memo[slot].one == one && table_memo[slot].two == two)
        return false;
    have = func_mask(e);

    for(i = 0; i < table_len && !pcas_check(); i++) {
        if(!table[i].funcs_known) {
            table[i].funcs = text_func_mask(table[i].from_text);
            table[i].funcs_known = true;
        }

        /*Fluxion: for efficiency, skip identities that need a function e doesn't have.
        id_Execute() only loads (parses) the identity if it gets past this.*/
        /*e-ffish-in-sea, it should be in your terminal ┐(￣∀￣)┌*/
        if(table[i].funcs & ~have)
            continue;

        changed |= id_Execute(e, &table[i], recursive);

        /*Break if changed to save time on the calculator becaus chances are good
        that after an identity is applied, we do not need to go through the rest.*/
        if(changed) {
            simplify(e, SIMP_COMMUTATIVE | SIMP_EVAL);
            break;
        }
    }

    if(!changed && !pcas_cancelled) {
        table_memo[slot].one = one;
        table_memo[slot].two = two;
    }
    return changed;
}

void id_UnloadTable(pcas_id_t *table, unsigned table_len) {
    unsigned i;
    for(i = 0; i < table_len; i++)
        id_Unload(&table[i]);
}

#include "derivative.h"
void id_UnloadAll() {
    id_UnloadTable(id_general, ID_NUM_GENERAL);
    id_UnloadTable(id_trig_identities, ID_NUM_TRIG_IDENTITIES);
    id_UnloadTable(id_trig_constants, ID_NUM_TRIG_CONSTANTS);
    id_UnloadTable(id_trig_inv_constants, ID_NUM_TRIG_INV_CONSTANTS);
    id_UnloadTable(id_hyperbolic, ID_NUM_HYPERBOLIC);
    id_UnloadTable(id_complex, ID_NUM_COMPLEX);

    id_UnloadTable(id_derivative, ID_NUM_DERIV);

    id_Unload(&id_deriv_power_rule);
    id_Unload(&id_deriv_constant_rule);
    id_Unload(&id_deriv_product_rule);
}
