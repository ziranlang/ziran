#ifndef PLATFORM_H
#define PLATFORM_H

#include "app.h"

enum {
    PlatformExpose = 1,
    PlatformQuit = 2,
    PlatformClick = 4,
    PlatformRelease = 8,
    PlatformKey = 16,
};

int platform_open(const App *a);
int platform_apply(const App *a);
void platform_redraw(const App *a);
int platform_poll(int timeout_ms, int *x, int *y,
                   unsigned long *keysym, char *text, int textcap);
void platform_close(void);

int platform_text_width(int size, const char *s);
int platform_text_height(int size);

#endif
