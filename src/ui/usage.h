#ifndef FLUXION_USAGE_H
#define FLUXION_USAGE_H

/* the lines of a command's usage page, by its catalog word. a ! at the start of a line makes it blue. 0 when the command has no page of its own */
int usage_lines(const char *word, const char **out, int max);

#endif
