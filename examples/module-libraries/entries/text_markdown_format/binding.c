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
  Value v_parseDocument =
      zx_import("../../../../modules/text/markdown_format.c", "parseDocument");
  zx_set(api, "parseDocument", v_parseDocument);
  zxv_export("parseDocument", v_parseDocument, "any");
  Value v_parseInline =
      zx_import("../../../../modules/text/markdown_format.c", "parseInline");
  zx_set(api, "parseInline", v_parseInline);
  zxv_export("parseInline", v_parseInline, "any");
  Value v_renderHtml =
      zx_import("../../../../modules/text/markdown_format.c", "renderHtml");
  zx_set(api, "renderHtml", v_renderHtml);
  zxv_export("renderHtml", v_renderHtml, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; parseDocument: any; parseInline: "
             "any; renderHtml: any }");
}
