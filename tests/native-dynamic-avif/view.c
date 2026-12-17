#include <ziran_value.h>

zx_value zx_view(void) {
  zx_value paths = zxv_list(zxv_string("assets/probe.avif"));
  zx_value picture =
      zx_assets_asset(zxv_service("assets"), zxv_get(paths, zxv_number(0)));
  zx_value image =
      zxv_record("tag", zxv_string("img"), "props",
                 zxv_record("src", picture, "w", zxv_number(128), "h", zxv_number(128)),
                 "children", zxv_array());
  zx_value window = zxv_record(
      "tag", zxv_string("window"), "props",
      zxv_record("title", zxv_string("Dynamic AVIF regression"), "w", zxv_number(192),
                 "h", zxv_number(128), "bg", zxv_string("#ffffff")),
      "children",
      zxv_list(zxv_record("tag", zxv_string("div"), "props", zxv_object(), "children",
                          zxv_list(image))));
  return window;
}
