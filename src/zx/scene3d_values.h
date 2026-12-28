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

/* Allocates a native triangle buffer owned by the returned value. Fill the
 * arrays once, before handing the value to a bufferGeometry element. */
ZxValue zx_scene3d_buffer(ZxRuntime *, Scene3dGeometry **);
int zx_scene3d_generic_property(const char *key);
void zx_scene3d_apply(ZxScene3dValues *, Scene3dNode *, ZxValue props);

Scene3dNode *zx_scene3d_properties(ZxScene3dValues *values, const char *name,
                                   ZxValue props);
#endif
