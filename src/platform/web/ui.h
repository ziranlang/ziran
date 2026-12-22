#ifndef ZIRAN_WEB_UI_H
#define ZIRAN_WEB_UI_H
#include "../../zx/runtime.h"

ZxRuntime *zx_web_runtime(void);
int web_ui_call(ZxNative fn, const ZxValue *args, size_t count, double *out);
ZxValue web_semantic_activate(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t count);
void web_images_changed(void);

#endif
