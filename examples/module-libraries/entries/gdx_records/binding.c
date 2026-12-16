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
  Value v_BaseDrawable = zx_import("../../../../modules/gdx/records.c", "BaseDrawable");
  zx_set(api, "BaseDrawable", v_BaseDrawable);
  zxv_export("BaseDrawable", v_BaseDrawable, "any");
  Value v_ButtonStyle = zx_import("../../../../modules/gdx/records.c", "ButtonStyle");
  zx_set(api, "ButtonStyle", v_ButtonStyle);
  zxv_export("ButtonStyle", v_ButtonStyle, "any");
  Value v_LabelStyle = zx_import("../../../../modules/gdx/records.c", "LabelStyle");
  zx_set(api, "LabelStyle", v_LabelStyle);
  zxv_export("LabelStyle", v_LabelStyle, "any");
  Value v_ListStyle = zx_import("../../../../modules/gdx/records.c", "ListStyle");
  zx_set(api, "ListStyle", v_ListStyle);
  zxv_export("ListStyle", v_ListStyle, "any");
  Value v_ModelData = zx_import("../../../../modules/gdx/records.c", "ModelData");
  zx_set(api, "ModelData", v_ModelData);
  zxv_export("ModelData", v_ModelData, "any");
  Value v_ModelNode = zx_import("../../../../modules/gdx/records.c", "ModelNode");
  zx_set(api, "ModelNode", v_ModelNode);
  zxv_export("ModelNode", v_ModelNode, "any");
  Value v_VertexAttribute =
      zx_import("../../../../modules/gdx/records.c", "VertexAttribute");
  zx_set(api, "VertexAttribute", v_VertexAttribute);
  zxv_export("VertexAttribute", v_VertexAttribute, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; BaseDrawable: any; ButtonStyle: "
             "any; LabelStyle: any; ListStyle: any; ModelData: any; ModelNode: any; "
             "VertexAttribute: any }");
}
