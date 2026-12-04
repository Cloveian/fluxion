/* no window, for the nspire-key build on the pc (window_pc.c wants SCREEN_RESIZABLE, which _TINSPIRE turns off) */
#include <stdbool.h>
#include "device/pc/window_pc.h"

bool window_open(const char *t) { (void)t; return false; }
void window_present(void) {}
void window_close(void) {}
void window_fullscreen_toggle(void) {}
void window_sync(void) {}
void window_rescale(void) {}
void window_zoom(int s) { (void)s; }
void window_set_pixels(bool on) { (void)on; }
void window_point(float wx, float wy, int *x, int *y) { *x = (int)wx; *y = (int)wy; }
int window_show(const char *t) { (void)t; return 0; }
