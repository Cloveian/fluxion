#ifndef __TICE__
#ifndef _TINSPIRE
#define _POSIX_C_SOURCE 200809L /* readlink */
#endif

/* PC and nspire side of store.h. a file per slot in build-pc/store/ (made on first
   save), so the window remembers across runs like the calculator does. relative to
   wherever it's run from, which is the repo root for everything in the makefile.
   a file called portable next to the program moves that to fluxion-data/ beside it.
   on the nspire it's /documents/fluxion/ */

#include "device/store.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _TINSPIRE
#include <unistd.h>
#endif

#ifdef _TINSPIRE
#define PARENT "/documents"
#define DIR "/documents/fluxion" /* no .tns on them, so the nspire's file browser leaves them out */
#else
#define PARENT "build-pc"
#define DIR "build-pc/store"
#endif

#ifdef _TINSPIRE
#define portable_dir() ((const char *)NULL)
#else
/* fluxion-data/ beside the program when a file called portable is there (the linux tarball has one), else NULL. web has no /proc so it's always NULL */
static const char *portable_dir(void) {
    static char dir[1024];
    static bool tried;
    char exe[900], marker[920];
    ssize_t n;
    char *slash;

    if(tried)
        return dir[0] != '\0' ? dir : NULL;
    tried = true;
    n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if(n <= 0)
        return NULL;
    exe[n] = '\0';
    slash = strrchr(exe, '/');
    if(slash == NULL)
        return NULL;
    *slash = '\0';
    snprintf(marker, sizeof marker, "%s/portable", exe);
    if(access(marker, F_OK) != 0)
        return NULL;
    snprintf(dir, sizeof dir, "%s/fluxion-data", exe);
    return dir;
}
#endif

static const char *path(const char *slot) {
    static char p[1100];
    const char *portable = portable_dir();

    if(portable != NULL)
        snprintf(p, sizeof p, "%s/%s", portable, slot);
    else
        snprintf(p, sizeof p, DIR "/%s", slot);
    return p;
}

bool store_save(const char *slot, const void *data, size_t n) {
    FILE *f;
    bool ok;
    const char *portable = portable_dir();

    if(portable != NULL) {
        mkdir(portable, 0755);
    } else {
        mkdir(PARENT, 0755);
        mkdir(DIR, 0755);
    }
    f = fopen(path(slot), "wb");
    if(f == NULL)
        return false;
    ok = n == 0 || fwrite(data, n, 1, f) == 1;
    ok = fclose(f) == 0 && ok;
    if(!ok)
        remove(path(slot));
    return ok;
}

size_t store_load(const char *slot, void *buf, size_t max) {
    FILE *f = fopen(path(slot), "rb");
    long size;

    if(f == NULL)
        return 0;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    rewind(f);
    if(size > 0 && max > 0 && fread(buf, 1, (size_t)size < max ? (size_t)size : max, f) == 0)
        size = 0;
    fclose(f);
    return size > 0 ? (size_t)size : 0;
}

void store_delete(const char *slot) {
    remove(path(slot));
}

#else
typedef int store_pc_unused; /* nothing here on the calculator */
#endif
