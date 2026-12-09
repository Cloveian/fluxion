#include "core/commands/commands.h"

#include <string.h>

#include "core/commands/applied.h"
#include "core/commands/calc1.h"
#include "core/commands/conic.h"
#include "core/commands/geom.h"
#include "core/commands/given.h"
#include "core/commands/piece.h"
#include "core/commands/polyfn.h"
#include "core/commands/range.h"
#include "core/commands/series.h"
#include "core/commands/shapes.h"
#include "core/commands/tri.h"

typedef bool (*command_fn)(const char *cmd, char *src);

static const struct {
    const char *name;
    command_fn run;
} table[] = {
    { "slope", geom_run }, { "dist", geom_run }, { "mid", geom_run }, { "par", geom_run }, { "perp", geom_run },
    { "fromroots", polyfn_run }, { "inverse", polyfn_run }, { "apart", polyfn_run }, { "divide", polyfn_run }, { "discriminant", polyfn_run }, { "parabola", polyfn_run },
    { "triangle", tri_run }, { "amplitude", tri_run }, { "pand", tri_run }, { "por", tri_run },
    { "ellipse", conic_run }, { "hyperbola", conic_run },
    { "piecewise", piece_run },
    { "circle", shapes_run }, { "rect", shapes_run }, { "square", shapes_run }, { "trap", shapes_run }, { "sphere", shapes_run },
    { "cyl", shapes_run }, { "cone", shapes_run }, { "cube", shapes_run }, { "box", shapes_run }, { "polygon", shapes_run },
    { "range", range_run },
    { "tangent", calc1_run }, { "critical", calc1_run }, { "extrema", calc1_run }, { "inflect", calc1_run }, { "implicit", calc1_run },
    { "increasing", calc1_run }, { "taylor", calc1_run }, { "normal", calc1_run }, { "subst", calc1_run },
    { "average", applied_run }, { "area", applied_run }, { "mvt", applied_run }, { "continuous", applied_run }, { "volume", applied_run },
    { "absolute", applied_run }, { "initial", applied_run }, { "riemann", applied_run }, { "linear", applied_run }, { "newton", applied_run },
    { "definition", applied_run }, { "delta", applied_run }, { "arclength", applied_run }, { "surface", applied_run }, { "toint", applied_run }, { "tosum", applied_run },
    { "sum", series_run }, { "product", series_run }, { "radius", series_run },
    { "given", given_run },
};

bool commands_run(const char *cmd, char *src) {
    unsigned i;

    for(i = 0; cmd != NULL && i < sizeof table / sizeof table[0]; i++)
        if(strcmp(cmd, table[i].name) == 0)
            return table[i].run(cmd, src);
    return false;
}
