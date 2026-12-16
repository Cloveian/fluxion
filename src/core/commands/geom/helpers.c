#include "core/commands/geom/geom_cmds.h"
#include "core/commands/geom.h"

#include "engine/cas/cas.h"

pcas_ast_t *minus(pcas_ast_t *a, pcas_ast_t *b) {
    return ast_MakeBinary(OP_ADD, a, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), b));
}
