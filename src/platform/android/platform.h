#ifndef PLATFORM_ANDROID_H
#define PLATFORM_ANDROID_H

struct android_app;

void platform_android_set_app(struct android_app *app);
void platform_android_a11y_transform(int *scale, int *x, int *y);

#endif
