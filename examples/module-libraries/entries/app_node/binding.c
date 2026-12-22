#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"));
  Value v_createNodeClient =
      zx_import("../../../../modules/app/node.c", "createNodeClient");
  zx_set(api, "createNodeClient", v_createNodeClient);
  zxv_export("createNodeClient", v_createNodeClient);
  Value v_nodeContract = zx_import("../../../../modules/app/node.c", "nodeContract");
  zx_set(api, "nodeContract", v_nodeContract);
  zxv_export("nodeContract", v_nodeContract);
  Value v_nodePageLimit = zx_import("../../../../modules/app/node.c", "nodePageLimit");
  zx_set(api, "nodePageLimit", v_nodePageLimit);
  zxv_export("nodePageLimit", v_nodePageLimit);
  zxv_export("Library", api);
}
