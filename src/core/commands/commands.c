#include "core/commands/commands.h"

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

/* false for a name that isn't the family's. piece, range and given are one command each, so a build drops the whole family */
typedef bool (*family_fn)(const char *cmd, char *src);

static const family_fn families[] = {
    geom_run, polyfn_run, tri_run, shapes_run, calc1_run, applied_run, series_run,
#if !defined(FLX_NO_ELLIPSE) || !defined(FLX_NO_HYPERBOLA)
    conic_run,
#endif
#ifndef FLX_NO_PIECEWISE
    piece_run,
#endif
#ifndef FLX_NO_RANGE
    range_run,
#endif
#ifndef FLX_NO_GIVEN
    given_run,
#endif
};

bool commands_run(const char *cmd, char *src) {
    unsigned i;

    for(i = 0; cmd != NULL && i < sizeof families / sizeof families[0]; i++)
        if(families[i](cmd, src))
            return true;
    return false;
}
