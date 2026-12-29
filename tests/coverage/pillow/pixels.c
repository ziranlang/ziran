#include <zx.h>

static void emit(Value value) {
  zxv_print(zxv_json_stringify(value));
}

static Value invalid(Value context, Value args) {
  (void)args;
  Value image = zx_get(context, 0);
  int which = (int)zx_number(zx_get(context, 1));
  if (which == 0) {
    return zx_method(image, "new", "L", zx_list(-1, 2));
  }
  if (which == 1) {
    return zx_method(image, "new", "invalid", zx_list(1, 1));
  }
  if (which == 2) {
    return zx_method(image, "getpixel", zx_list(-4, 0));
  }
  if (which == 3) {
    return zx_method(image, "putpixel", zx_list(0, 2), zx_list(1, 2, 3));
  }
  return zx_method(image, "putpixel", zx_list(0, 0), zx_list(1, 2));
}

static void bytes(Value data) {
  Value values = zx_array();
  for (int i = 0; i < zx_length(data); i++) {
    zx_set(values, i, zx_get(data, i));
  }
  emit(values);
}

int main(void) {
  Value image = zx_import("../../../modules/pillow/pil.c", "Image");
  Value rgb = zx_method(image, "new", "RGB", zx_list(3, 2), 0x030201);
  Value size = zx_get(rgb, "size");
  emit(zx_list(zx_get(rgb, "mode"), zx_get(rgb, "width"), zx_get(rgb, "height"),
               zx_get(size, 0), zx_get(size, 1)));
  emit(zx_method(rgb, "getpixel", zx_list(-3, -2)));
  Value before = zx_method(rgb, "tobytes");
  zx_method(rgb, "putpixel", zx_list(-1, -1), zx_list(-5, 128, 300));
  zx_method(rgb, "putpixel", zx_list(0, 1), zx_list(9, 8, 7));
  emit(zx_method(rgb, "getpixel", zx_list(2, 1)));
  bytes(before);
  bytes(zx_method(rgb, "tobytes"));
  Value rgba = zx_method(image, "new", "RGBA", zx_list(2, 1), zx_list(5, 6, 7));
  emit(zx_method(rgba, "getpixel", zx_list(0, 0)));
  zx_method(rgba, "putpixel", zx_list(1, 0), zx_list(1, 2, 3, 0));
  bytes(zx_method(rgba, "tobytes"));
  Value la = zx_method(image, "new", "LA", zx_list(1, 2), zx_list(13, 77));
  zx_method(la, "putpixel", zx_list(0, -2), zx_list(255, 0));
  emit(zx_method(la, "getpixel", zx_list(0, 1)));
  bytes(zx_method(la, "tobytes"));
  Value gray = zx_method(image, "new", "L", zx_list(2, 1));
  zx_method(gray, "putpixel", zx_list(-1, 0), 231);
  emit(zx_list(zx_method(gray, "getpixel", zx_list(0, 0)),
               zx_method(gray, "getpixel", zx_list(1, 0))));
  bytes(zx_method(zx_method(image, "new", "L", zx_list(0, 2)), "tobytes"));
  for (int i = 0; i < 5; i++) {
    Value result = zxv_protect(zxv_bind(invalid, zx_list(i < 2 ? image : rgb, i)));
    if (zx_truth(zx_get(result, 0))) {
      return 1;
    }
    emit(zx_list(zx_get(zx_get(result, 1), "kind")));
  }
  bytes(zx_method(rgb, "tobytes"));
  Value empty = zx_method(image, "new", "RGBA", zx_list(0, 5));
  emit(zx_list(zx_get(gray, "mode"), zx_get(la, "mode"), zx_get(rgb, "mode"),
               zx_get(empty, "mode")));
  emit(zx_list(zx_get(empty, "width"), zx_get(la, "width"), zx_get(rgb, "width")));
  emit(zx_list(zx_get(empty, "height"), zx_get(gray, "height"), zx_get(rgb, "height")));
  emit(zx_list(zx_get(empty, "size"), zx_get(gray, "size"), zx_get(la, "size")));
  return 0;
}
