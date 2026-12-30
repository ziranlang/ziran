/* Shared ZX value adapter for the C scene parser, independent of the UI host.
 */
#include "scene3d_values.h"
#include "numeric_views.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void dispose_uniform(void *data) {
  scene3d_uniform_release(data);
}

const ZxClass zx_scene3d_uniform_class = {"three.UniformSource", dispose_uniform, NULL, NULL};

static void dispose_buffer(void *data) {
  scene3d_geometry_clear(data);
  free(data);
}

static const ZxClass buffer_class = {"three.BufferGeometry", dispose_buffer, NULL, NULL};

ZxValue zx_scene3d_buffer(ZxRuntime *runtime, Scene3dGeometry **geometry) {
  *geometry = calloc(1, sizeof **geometry);
  if (!*geometry) {
    zx_error("cannot allocate 3D geometry");
  }
  return zx_userdata(runtime, &buffer_class, *geometry, zx_void());
}

static ZxValue evaluate(ZxScene3dValues *values, ZxValue value) {
  return values->evaluate(values->host, value);
}

static ZxValue get(ZxScene3dValues *values, ZxValue value, const char *key) {
  return zx_get(values->runtime, value, zx_utf8(values->runtime, key));
}

static char *text_value(ZxScene3dValues *values, ZxValue value) {
  return zx_to_utf8(values->runtime, evaluate(values, value));
}

int zx_scene3d_generic_property(const char *key) {
  static const char *const generic[] = {"children", "key",    "id",    "className",
                                        "style",    "when",   "title", "role",
                                        "tabIndex", "hidden", NULL};
  for (size_t i = 0; generic[i]; i++) {
    if (!strcmp(key, generic[i])) {
      return 1;
    }
  }
  return !strncmp(key, "on", 2) || !strncmp(key, "aria-", 5);
}

static double *scene3d_number_array(ZxScene3dValues *values, ZxValue array,
                                    const char *key, size_t *count) {
  *count = array.heap->length;
  double *numbers = malloc((*count ? *count : 1) * sizeof *numbers);
  if (!numbers) {
    zx_error("cannot allocate 3D property %s", key);
  }
  for (size_t i = 0; i < *count; i++) {
    ZxValue item = array.heap->items[i];
    if (item.type != ZX_NUMBER) {
      item = evaluate(values, item);
    }
    if (item.type != ZX_NUMBER) {
      free(numbers);
      return NULL;
    }
    numbers[i] = item.number;
  }
  return numbers;
}

/* The numbers of a Float32Array or another real-valued typed array, read
 * straight from its storage. NULL for any other value. */
static double *scene3d_typed_numbers(ZxValue value, const char *key, size_t *count) {
  int kind;
  const unsigned char *bytes = zx_numeric_elements(value, &kind, count);
  if (!bytes) {
    return NULL;
  }
  double *numbers = malloc((*count ? *count : 1) * sizeof *numbers);
  if (!numbers) {
    zx_error("cannot allocate 3D property %s", key);
  }
  for (size_t i = 0; i < *count; i++) {
    switch (kind) {
    case ZX_TA_F32: {
      float item;
      memcpy(&item, bytes + i * sizeof item, sizeof item);
      numbers[i] = item;
      break;
    }
    case ZX_TA_F64:
      memcpy(&numbers[i], bytes + i * sizeof(double), sizeof(double));
      break;
    case ZX_TA_U32: {
      uint32_t item;
      memcpy(&item, bytes + i * sizeof item, sizeof item);
      numbers[i] = item;
      break;
    }
    case ZX_TA_I32: {
      int32_t item;
      memcpy(&item, bytes + i * sizeof item, sizeof item);
      numbers[i] = item;
      break;
    }
    case ZX_TA_U16: {
      uint16_t item;
      memcpy(&item, bytes + i * sizeof item, sizeof item);
      numbers[i] = item;
      break;
    }
    case ZX_TA_I16: {
      int16_t item;
      memcpy(&item, bytes + i * sizeof item, sizeof item);
      numbers[i] = item;
      break;
    }
    case ZX_TA_U8:
    case ZX_TA_CLAMPED:
      numbers[i] = bytes[i];
      break;
    case ZX_TA_I8:
      numbers[i] = (int8_t)bytes[i];
      break;
    default:
      free(numbers);
      zx_error("3D property %s needs a real-valued typed array", key);
    }
  }
  return numbers;
}

static void scene3d_arguments(ZxScene3dValues *values, Scene3dNode *scene,
                              ZxValue args) {
  if (args.type != ZX_ARRAY) {
    zx_error("three element args must be an array");
  }
  for (size_t i = 0; i < args.heap->length; i++) {
    ZxValue item = evaluate(values, args.heap->items[i]);
    if (item.type == ZX_NUMBER || item.type == ZX_BOOLEAN) {
      scene3d_argument_number(scene, i, item.number);
    } else if (item.type == ZX_STRING) {
      char *text = text_value(values, item);
      scene3d_argument_text(scene, i, text);
      free(text);
    } else if (item.type == ZX_ARRAY) {
      size_t count;
      double *numbers = scene3d_number_array(values, item, "args", &count);
      if (!numbers) {
        zx_error("three element args arrays must contain numbers");
      }
      scene3d_argument_numbers(scene, i, numbers, count);
      free(numbers);
    } else if (item.type == ZX_USERDATA) {
      size_t count;
      double *numbers = scene3d_typed_numbers(item, "args", &count);
      if (!numbers) {
        zx_error("three element args must be numbers, strings or number arrays");
      }
      scene3d_argument_numbers(scene, i, numbers, count);
      free(numbers);
    } else {
      zx_error("three element args must be numbers, strings or number arrays");
    }
  }
}

static void scene3d_uniforms(ZxScene3dValues *values, Scene3dNode *scene,
                             ZxValue uniforms) {
  if (uniforms.type != ZX_OBJECT) {
    zx_error("uniforms must be an object of { value } entries");
  }
  for (size_t i = 0; i < uniforms.heap->length; i++) {
    char *name = text_value(values, uniforms.heap->keys[i]);
    ZxValue entry = evaluate(values, uniforms.heap->items[i]);
    ZxValue value = entry.type == ZX_OBJECT
                        ? evaluate(values, get(values, entry, "value"))
                        : zx_void();
    AppImage image;
    Scene3dUniformSource *source = zx_userdata_data(value, &zx_scene3d_uniform_class);
    if (source) {
      scene3d_uniform_bind(scene, name, source);
    } else if (value.type == ZX_NUMBER || value.type == ZX_BOOLEAN) {
      scene3d_uniform_number(scene, name, value.number);
    } else if (value.type == ZX_STRING) {
      char *color = text_value(values, value);
      scene3d_uniform_color(scene, name, color);
      free(color);
    } else if (value.type == ZX_ARRAY) {
      size_t count;
      double *numbers = scene3d_number_array(values, value, name, &count);
      if (!numbers) {
        zx_error("uniform %s arrays must contain numbers", name);
      }
      scene3d_uniform_vector(scene, name, numbers, count);
      free(numbers);
    } else if (value.type == ZX_OBJECT && values->image(values->host, value, &image)) {
      scene3d_uniform_image(scene, name, image);
    } else {
      zx_error("uniform %s needs { value: number, numbers, color or image }", name);
    }
    free(name);
  }
}

static void scene3d_property(ZxScene3dValues *values, Scene3dNode *scene,
                             const char *key, ZxValue value) {
  AppImage image;
  if (value.type == ZX_VOID || value.type == ZX_NULL) {
    return;
  }
  if (!strcmp(key, "dpr") && value.type != ZX_NUMBER) {
    zx_error("threeCanvas.dpr must be a number");
  }
  if (value.type == ZX_NUMBER || value.type == ZX_BOOLEAN) {
    scene3d_number(scene, key, value.number);
  } else if (value.type == ZX_STRING) {
    char *text = text_value(values, value);
    scene3d_text(scene, key, text);
    free(text);
  } else if (value.type == ZX_ARRAY && !strcmp(key, "args")) {
    scene3d_arguments(values, scene, value);
  } else if (value.type == ZX_ARRAY) {
    if (value.heap->length == 3 && value.heap->items[0].type == ZX_NUMBER &&
        value.heap->items[1].type == ZX_NUMBER &&
        value.heap->items[2].type == ZX_NUMBER) {
      double xyz[] = {value.heap->items[0].number, value.heap->items[1].number,
                      value.heap->items[2].number};
      scene3d_numbers(scene, key, xyz, 3);
      return;
    }
    size_t count;
    double *numbers = scene3d_number_array(values, value, key, &count);
    if (!numbers) {
      zx_error("3D property %s must contain numbers", key);
    }
    scene3d_numbers(scene, key, numbers, count);
    free(numbers);
  } else if (value.type == ZX_USERDATA && !strcmp(key, "geometryBuffer")) {
    Scene3dGeometry *geometry = zx_userdata_data(value, &buffer_class);
    if (!geometry) {
      zx_error("geometryBuffer requires an immutable 3D geometry");
    }
    scene3d_geometry_share(scene, geometry);
  } else if (value.type == ZX_USERDATA) {
    size_t count;
    double *numbers = scene3d_typed_numbers(value, key, &count);
    if (!numbers) {
      zx_error("unsupported value for 3D property %s", key);
    }
    scene3d_numbers(scene, key, numbers, count);
    free(numbers);
  } else if (value.type == ZX_OBJECT && !strcmp(key, "uniforms")) {
    scene3d_uniforms(values, scene, value);
  } else if (value.type == ZX_OBJECT && values->image(values->host, value, &image)) {
    scene3d_image(scene, key, image);
  } else if (value.type == ZX_OBJECT) {
    for (size_t i = 0; i < value.heap->length; i++) {
      char *field = text_value(values, value.heap->keys[i]);
      size_t length = strlen(key) + strlen(field) + 2;
      char *pierced = malloc(length);
      if (!pierced) {
        zx_error("cannot allocate 3D property %s", key);
      }
      snprintf(pierced, length, "%s-%s", key, field);
      scene3d_property(values, scene, pierced, evaluate(values, value.heap->items[i]));
      free(pierced);
      free(field);
    }
  } else {
    zx_error("unsupported value for 3D property %s", key);
  }
}

Scene3dNode *zx_scene3d_properties(ZxScene3dValues *values, const char *name,
                                   ZxValue props) {
  Scene3dNode *scene = scene3d_create(name);
  if (scene) {
    zx_scene3d_apply(values, scene, props);
  }
  return scene;
}

/* Property names repeat on every frame. Most fit the caller's buffer. */
static int short_name(ZxValue name, char *text, size_t size) {
  if (name.type != ZX_STRING || name.heap->length >= size) {
    return 0;
  }
  for (size_t i = 0; i < name.heap->length; i++) {
    uint16_t unit = name.heap->text[i];
    if (!unit || unit > 127) {
      return 0;
    }
    text[i] = (char)unit;
  }
  text[name.heap->length] = 0;
  return 1;
}

void zx_scene3d_apply(ZxScene3dValues *values, Scene3dNode *scene, ZxValue props) {
  for (size_t i = 0; i < props.heap->length; i++) {
    char name[32], *owned = NULL;
    if (!short_name(props.heap->keys[i], name, sizeof name)) {
      owned = text_value(values, props.heap->keys[i]);
    }
    const char *key = owned ? owned : name;
    if (strcmp(key, "sceneImmutable") && strcmp(key, "suspendWhenHidden") &&
        !zx_scene3d_generic_property(key)) {
      scene3d_property(values, scene, key, evaluate(values, props.heap->items[i]));
    }
    free(owned);
  }
}
