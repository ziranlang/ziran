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
  Value v_memberText = zx_import("../../../../modules/json/members.ts", "memberText");
  zx_set(api, "memberText", v_memberText);
  zxv_export("memberText", v_memberText, "any");
  Value v_objectMembers =
      zx_import("../../../../modules/json/members.ts", "objectMembers");
  zx_set(api, "objectMembers", v_objectMembers);
  zxv_export("objectMembers", v_objectMembers, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; memberText: any; objectMembers: any }");
}
