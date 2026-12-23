#ifndef ZIRAN_ZX_HOT_CODE_H
#define ZIRAN_ZX_HOT_CODE_H
#include "runtime.h"

/* `ziran run` starts a program at once and compiles its busiest functions while
 * it runs. COMPILER builds them from the image in descriptor IMAGE, a few at a time,
 * into LIBRARY, LIBRARY.1 and so on. When nothing new is busy, one LIBRARY of them all
 * takes their place. Later runs of the same image load it at the start. DIGEST names
 * the image. The runtime must hold the image already. ZIRAN_HOT_CODE names the seconds
 * of computing before the first look, or 0 to interpret everything. */
void zx_hot_code_begin(ZxRuntime *, int image, const char *digest, const char *library,
                       const char *compiler);
#endif
