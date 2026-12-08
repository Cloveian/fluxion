#ifndef TRACE_H
#define TRACE_H

#include "ast.h"

/*PC debug builds only, FLX_TRACE=1 prints a report at exit, every hook is empty elsewhere*/
#if defined(COMPILE_PC) && defined(DEBUG)

extern int trace_enabled;

void trace_hit(const char *name);
void trace_tree(const char *name, pcas_ast_t *e);
void trace_rule(const char *text, int hit);

#define TRACE(name) do { if(trace_enabled) trace_hit(name); } while(0)
#define TRACE_TREE(name, e) do { if(trace_enabled) trace_tree(name, e); } while(0)
#define TRACE_RULE(text, hit) do { if(trace_enabled) trace_rule(text, hit); } while(0)

#else

#define TRACE(name) ((void)0)
#define TRACE_TREE(name, e) ((void)0)
#define TRACE_RULE(text, hit) ((void)0)

#endif

#endif
