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
  Value v_format = zx_import("../../../../modules/csv/csv.ts", "format");
  zx_set(api, "format", v_format);
  zxv_export("format", v_format, "any");
  Value v_formatRfc4180 = zx_import("../../../../modules/csv/csv.ts", "formatRfc4180");
  zx_set(api, "formatRfc4180", v_formatRfc4180);
  zxv_export("formatRfc4180", v_formatRfc4180, "any");
  Value v_formatTsv = zx_import("../../../../modules/csv/csv.ts", "formatTsv");
  zx_set(api, "formatTsv", v_formatTsv);
  zxv_export("formatTsv", v_formatTsv, "any");
  Value v_parse = zx_import("../../../../modules/csv/csv.ts", "parse");
  zx_set(api, "parse", v_parse);
  zxv_export("parse", v_parse, "any");
  Value v_parseRfc4180 = zx_import("../../../../modules/csv/csv.ts", "parseRfc4180");
  zx_set(api, "parseRfc4180", v_parseRfc4180);
  zxv_export("parseRfc4180", v_parseRfc4180, "any");
  Value v_parseTsv = zx_import("../../../../modules/csv/csv.ts", "parseTsv");
  zx_set(api, "parseTsv", v_parseTsv);
  zxv_export("parseTsv", v_parseTsv, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; format: any; formatRfc4180: any; "
             "formatTsv: any; parse: any; parseRfc4180: any; parseTsv: any }");
}
