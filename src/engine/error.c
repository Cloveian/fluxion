#include "error.h"
#include "trace.h"

#include <stdlib.h>

const char *error_text[AMOUNT_ERRORS] = {
    "Success",

    "Generic failure",

    "AST operation not allowed",
    "AST index out of bounds",

    "Invalid token",

    "Bad operator",
    "Unmatched closing parentheses",
    "Bad comma",

    "No mapping for symbol",

    "Out of memory",
    "Infinity only goes where a limit heads",
};

/*Fluxion: see error.h*/
bool pcas_oom = false;
bool pcas_cancelled = false;

#ifdef COMPILE_PC
/*fault injection for the tests. PCAS_FAIL_ALLOC=n makes the nth allocation fail,
  so a script can walk n up and find every site that can't take a NULL*/
static unsigned long alloc_count = 0, fail_at = 0;

__attribute__((constructor)) static void read_fail_env(void) {
    const char *s = getenv("PCAS_FAIL_ALLOC");

    fail_at = s != NULL ? strtoul(s, NULL, 10) : 0;
}

#define fail_this_one() (fail_at != 0 && ++alloc_count == fail_at)
#else
#define fail_this_one() false
#endif

static void *hit(void *p) {
    if(p == NULL)
        pcas_oom = pcas_cancelled = true;
    return p;
}

#ifdef __TICE__
#define POOL_SPARE_MAX 128 /*blocks kept per pool*/
#else
#define POOL_SPARE_MAX 1024 /*blocks kept per pool, a big tree freed overflows 128*/
#endif
static pcas_pool_t *pools = NULL;

static void pools_flush(void) {
    pcas_pool_t *p;
    void *x;

    for(p = pools; p != NULL; p = p->next) {
        while((x = p->spare) != NULL) {
            p->spare = *(void **)x;
            free(x);
        }
        p->n = 0;
    }
}

/*malloc, and when it says no once more with the pools' spares given back*/
static void *raw_malloc(size_t size) {
    void *x = malloc(size);

    if(x == NULL) {
        pools_flush();
        x = malloc(size);
    }
    return x;
}

void *pcas_malloc(size_t size) {
    TRACE("pcas_malloc");
    return hit(fail_this_one() ? NULL : raw_malloc(size));
}

void *pcas_calloc(size_t count, size_t size) {
    void *x;

    if(fail_this_one())
        return hit(NULL);
    x = calloc(count, size);
    if(x == NULL) {
        pools_flush();
        x = calloc(count, size);
    }
    return hit(x);
}

void *pcas_realloc(void *old, size_t size) {
    void *x;

    if(fail_this_one())
        return hit(NULL);
    x = realloc(old, size);
    if(x == NULL) {
        pools_flush();
        x = realloc(old, size);
    }
    return hit(x);
}

void *pcas_pool_alloc(pcas_pool_t *p, size_t size) {
    void *x;

    if(fail_this_one())
        return hit(NULL);
#ifdef PCAS_NO_POOL /*-DPCAS_NO_POOL for the sanitizers, a spare block can't be seen being used after it's freed*/
    return hit(raw_malloc(size));
#endif
    if(!p->listed) {
        p->next = pools;
        pools = p;
        p->listed = true;
    }
    if((x = p->spare) != NULL) {
        TRACE("pool reused");
        p->spare = *(void **)x;
        p->n--;
        return x;
    }
    TRACE("pcas_malloc");
    return hit(raw_malloc(size));
}

void pcas_pool_free(pcas_pool_t *p, void *x) {
    if(x == NULL)
        return;
#ifdef PCAS_NO_POOL
    free(x);
    return;
#endif
    if(p->n < POOL_SPARE_MAX) {
        *(void **)x = p->spare;
        p->spare = x;
        p->n++;
    } else {
        free(x);
    }
}