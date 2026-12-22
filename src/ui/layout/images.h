#ifndef ZIRAN_LAYOUT_IMAGES_H
#define ZIRAN_LAYOUT_IMAGES_H
#include "../../app.h"
/* The host probes encoded bytes; sizing remains in the portable layout core.
 * A host that is still decoding answers -1 and lays out again afterwards. */
void layout_image_measure_host(int (*measure)(const AppImage *, int *, int *));
int layout_image_measure(AppImage *image);
#endif
