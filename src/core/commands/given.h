#ifndef FLUXION_GIVEN_H
#define FLUXION_GIVEN_H

#include <stdbool.h>

/* given(integral(f,x,1,5)=9.2, ..., integral(f,x,1,4)): the line inside given( as src, cut up. false if cmd isn't given. pushes the answer or what's wrong */
bool given_run(const char *cmd, char *src);

/* the steps page for it. NULL when it opened, or what to say */
const char *given_work(const char *cmd, char *src);

#endif
