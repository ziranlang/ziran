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
  Value v_BaseDrawable = zx_import("ziran/gdx/records", "BaseDrawable");
  zx_set(api, "BaseDrawable", v_BaseDrawable);
  zxv_export("BaseDrawable", v_BaseDrawable);
  Value v_BlendingAttribute = zx_import("ziran/gdx/records", "BlendingAttribute");
  zx_set(api, "BlendingAttribute", v_BlendingAttribute);
  zxv_export("BlendingAttribute", v_BlendingAttribute);
  Value v_Bounds = zx_import("ziran/gdx/records", "Bounds");
  zx_set(api, "Bounds", v_Bounds);
  zxv_export("Bounds", v_Bounds);
  Value v_ButtonStyle = zx_import("ziran/gdx/records", "ButtonStyle");
  zx_set(api, "ButtonStyle", v_ButtonStyle);
  zxv_export("ButtonStyle", v_ButtonStyle);
  Value v_ColorAttribute = zx_import("ziran/gdx/records", "ColorAttribute");
  zx_set(api, "ColorAttribute", v_ColorAttribute);
  zxv_export("ColorAttribute", v_ColorAttribute);
  Value v_DepthTestAttribute = zx_import("ziran/gdx/records", "DepthTestAttribute");
  zx_set(api, "DepthTestAttribute", v_DepthTestAttribute);
  zxv_export("DepthTestAttribute", v_DepthTestAttribute);
  Value v_Element = zx_import("ziran/gdx/records", "Element");
  zx_set(api, "Element", v_Element);
  zxv_export("Element", v_Element);
  Value v_Glyph = zx_import("ziran/gdx/records", "Glyph");
  zx_set(api, "Glyph", v_Glyph);
  zxv_export("Glyph", v_Glyph);
  Value v_JsonValue = zx_import("ziran/gdx/records", "JsonValue");
  zx_set(api, "JsonValue", v_JsonValue);
  zxv_export("JsonValue", v_JsonValue);
  Value v_LabelStyle = zx_import("ziran/gdx/records", "LabelStyle");
  zx_set(api, "LabelStyle", v_LabelStyle);
  zxv_export("LabelStyle", v_LabelStyle);
  Value v_ListStyle = zx_import("ziran/gdx/records", "ListStyle");
  zx_set(api, "ListStyle", v_ListStyle);
  zxv_export("ListStyle", v_ListStyle);
  Value v_MeshBuilder = zx_import("ziran/gdx/records", "MeshBuilder");
  zx_set(api, "MeshBuilder", v_MeshBuilder);
  zxv_export("MeshBuilder", v_MeshBuilder);
  Value v_ModelData = zx_import("ziran/gdx/records", "ModelData");
  zx_set(api, "ModelData", v_ModelData);
  zxv_export("ModelData", v_ModelData);
  Value v_ModelMesh = zx_import("ziran/gdx/records", "ModelMesh");
  zx_set(api, "ModelMesh", v_ModelMesh);
  zxv_export("ModelMesh", v_ModelMesh);
  Value v_ModelNode = zx_import("ziran/gdx/records", "ModelNode");
  zx_set(api, "ModelNode", v_ModelNode);
  zxv_export("ModelNode", v_ModelNode);
  Value v_ModelParameters = zx_import("ziran/gdx/records", "ModelParameters");
  zx_set(api, "ModelParameters", v_ModelParameters);
  zxv_export("ModelParameters", v_ModelParameters);
  Value v_NativeInputConfiguration =
      zx_import("ziran/gdx/records", "NativeInputConfiguration");
  zx_set(api, "NativeInputConfiguration", v_NativeInputConfiguration);
  zxv_export("NativeInputConfiguration", v_NativeInputConfiguration);
  Value v_NinePatchDrawable = zx_import("ziran/gdx/records", "NinePatchDrawable");
  zx_set(api, "NinePatchDrawable", v_NinePatchDrawable);
  zxv_export("NinePatchDrawable", v_NinePatchDrawable);
  Value v_ParticleEmitter = zx_import("ziran/gdx/records", "ParticleEmitter");
  zx_set(api, "ParticleEmitter", v_ParticleEmitter);
  zxv_export("ParticleEmitter", v_ParticleEmitter);
  Value v_TextureAtlasParameter =
      zx_import("ziran/gdx/records", "TextureAtlasParameter");
  zx_set(api, "TextureAtlasParameter", v_TextureAtlasParameter);
  zxv_export("TextureAtlasParameter", v_TextureAtlasParameter);
  Value v_VertexAttribute = zx_import("ziran/gdx/records", "VertexAttribute");
  zx_set(api, "VertexAttribute", v_VertexAttribute);
  zxv_export("VertexAttribute", v_VertexAttribute);
  zxv_export("Library", api);
}
