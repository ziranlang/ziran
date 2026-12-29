#include <zx.h>

static Value oversized(Value rgba, Value args) {
  (void)args;
  return zx_method(rgba, "putpixel", zx_list(0, 0), zx_list(1, 2, 3, 4, 5));
}

static void emit(Value value) {
  zxv_print(zxv_json_stringify(value));
}

int main(void) {
  Value image = zx_import("../../../modules/pillow/pil.c", "Image");
  Value gray = zx_method(image, "new", "L", zx_list(2, 1), 256);
  zx_method(gray, "putpixel", zx_list(0, 0), -1);
  Value data = zx_method(gray, "tobytes");
  emit(zx_list(zx_get(data, 0), zx_get(data, 1)));
  Value la = zx_method(image, "new", "LA", zx_list(2, 1), 0x12345678);
  emit(zx_method(la, "getpixel", zx_list(1, 0)));
  zx_method(la, "putpixel", zx_list(0, 0), zx_list(-3));
  data = zx_method(la, "tobytes");
  emit(zx_list(zx_get(data, 0), zx_get(data, 1), zx_get(data, 2), zx_get(data, 3)));
  Value rgba = zx_method(image, "new", "RGBA", zx_list(1, 1), zx_list(0x12345678));
  emit(zx_method(rgba, "getpixel", zx_list(0, 0)));
  Value result = zxv_protect(zxv_bind(oversized, rgba));
  if (zx_truth(zx_get(result, 0))) {
    return 1;
  }
  emit(zx_list(zx_get(zx_get(result, 1), "kind"),
               zx_method(rgba, "getpixel", zx_list(0, 0))));
  return 0;
}
