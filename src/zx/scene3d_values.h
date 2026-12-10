#ifndef ZIRAN_ZX_SCENE3D_VALUES_H
#define ZIRAN_ZX_SCENE3D_VALUES_H
#include "../ui/scene3d.h"
#include "runtime.h"

typedef struct {
  ZxRuntime *runtime;
  void *host;
  ZxValue (*evaluate)(void *host, ZxValue value);
  int (*image)(void *host, ZxValue value, AppImage *image);
} ZxScene3dValues;

Scene3dNode *zx_scene3d_properties(ZxScene3dValues *values, const char *name,
                                   ZxValue props);
#endif
