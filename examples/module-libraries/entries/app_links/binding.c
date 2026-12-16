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
  Value v_decodeLinkRead =
      zx_import("../../../../modules/app/links.c", "decodeLinkRead");
  zx_set(api, "decodeLinkRead", v_decodeLinkRead);
  zxv_export("decodeLinkRead", v_decodeLinkRead, "any");
  Value v_decodeLinkReceipt =
      zx_import("../../../../modules/app/links.c", "decodeLinkReceipt");
  zx_set(api, "decodeLinkReceipt", v_decodeLinkReceipt);
  zxv_export("decodeLinkReceipt", v_decodeLinkReceipt, "any");
  Value v_encodeLinkEdit =
      zx_import("../../../../modules/app/links.c", "encodeLinkEdit");
  zx_set(api, "encodeLinkEdit", v_encodeLinkEdit);
  zxv_export("encodeLinkEdit", v_encodeLinkEdit, "any");
  Value v_installedLinksContract =
      zx_import("../../../../modules/app/links.c", "installedLinksContract");
  zx_set(api, "installedLinksContract", v_installedLinksContract);
  zxv_export("installedLinksContract", v_installedLinksContract, "any");
  Value v_linkEndpoints = zx_import("../../../../modules/app/links.c", "linkEndpoints");
  zx_set(api, "linkEndpoints", v_linkEndpoints);
  zxv_export("linkEndpoints", v_linkEndpoints, "any");
  Value v_linkVersion = zx_import("../../../../modules/app/links.c", "linkVersion");
  zx_set(api, "linkVersion", v_linkVersion);
  zxv_export("linkVersion", v_linkVersion, "any");
  Value v_roundSeconds = zx_import("../../../../modules/app/links.c", "roundSeconds");
  zx_set(api, "roundSeconds", v_roundSeconds);
  zxv_export("roundSeconds", v_roundSeconds, "any");
  Value v_validLinkName = zx_import("../../../../modules/app/links.c", "validLinkName");
  zx_set(api, "validLinkName", v_validLinkName);
  zxv_export("validLinkName", v_validLinkName, "any");
  Value v_validLinks = zx_import("../../../../modules/app/links.c", "validLinks");
  zx_set(api, "validLinks", v_validLinks);
  zxv_export("validLinks", v_validLinks, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; decodeLinkRead: any; decodeLinkReceipt: "
      "any; encodeLinkEdit: any; installedLinksContract: any; linkEndpoints: any; "
      "linkVersion: any; roundSeconds: any; validLinkName: any; validLinks: any }");
}
