#include "core/commands/series.h"
#include "core/commands/series/shared.h"

#include <string.h>

/* sum(, product( and radius(, each in its own file */

bool series_run(const char *cmd, char *src) {
    if(cmd == NULL)
        return false;
#ifndef FLX_NO_RADIUS
    if(strcmp(cmd, "radius") == 0) {
        series_radius_run(src);
        return true;
    }
#endif
#if !defined(FLX_NO_SUM) || !defined(FLX_NO_PRODUCT)
    return series_sum_run(cmd, src);
#else
    (void)src;
    return false;
#endif
}

bool series_has(const char *cmd) {
    return strcmp(cmd, "sum") == 0 || strcmp(cmd, "product") == 0 || strcmp(cmd, "radius") == 0;
}

const char *series_work(const char *cmd, char *src) {
#ifndef FLX_NO_RADIUS
    if(cmd[0] == 'r')
        return series_radius_work(src);
#endif
#if !defined(FLX_NO_SUM) || !defined(FLX_NO_PRODUCT)
    return series_sum_work(cmd, src);
#else
    (void)cmd;
    (void)src;
    return "no steps";
#endif
}
