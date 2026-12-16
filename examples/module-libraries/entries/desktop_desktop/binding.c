#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"),
             "(...pairs: any[]) => any");
  Value v_desktopArtwork =
      zx_import("../../../../modules/desktop/desktop.ts", "desktopArtwork");
  zx_set(api, "desktopArtwork", v_desktopArtwork);
  zxv_export("desktopArtwork", v_desktopArtwork, "any");
  Value v_desktopCapabilities =
      zx_import("../../../../modules/desktop/desktop.ts", "desktopCapabilities");
  zx_set(api, "desktopCapabilities", v_desktopCapabilities);
  zxv_export("desktopCapabilities", v_desktopCapabilities, "any");
  Value v_desktopHandlers =
      zx_import("../../../../modules/desktop/desktop.ts", "desktopHandlers");
  zx_set(api, "desktopHandlers", v_desktopHandlers);
  zxv_export("desktopHandlers", v_desktopHandlers, "any");
  Value v_desktopRequest =
      zx_import("../../../../modules/desktop/desktop.ts", "desktopRequest");
  zx_set(api, "desktopRequest", v_desktopRequest);
  zxv_export("desktopRequest", v_desktopRequest, "any");
  Value v_desktopVolumes =
      zx_import("../../../../modules/desktop/desktop.ts", "desktopVolumes");
  zx_set(api, "desktopVolumes", v_desktopVolumes);
  zxv_export("desktopVolumes", v_desktopVolumes, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; desktopArtwork: any; desktopCapabilities: "
      "any; desktopHandlers: any; desktopRequest: any; desktopVolumes: any }");
}
