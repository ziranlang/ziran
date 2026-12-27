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
  Value v_AmbientCubemap = zx_import("ziran/gdx/vector3", "AmbientCubemap");
  zx_set(api, "AmbientCubemap", v_AmbientCubemap);
  zxv_export("AmbientCubemap", v_AmbientCubemap);
  Value v_BoundingBox = zx_import("ziran/gdx/vector3", "BoundingBox");
  zx_set(api, "BoundingBox", v_BoundingBox);
  zxv_export("BoundingBox", v_BoundingBox);
  Value v_DirectionalLight = zx_import("ziran/gdx/vector3", "DirectionalLight");
  zx_set(api, "DirectionalLight", v_DirectionalLight);
  zxv_export("DirectionalLight", v_DirectionalLight);
  Value v_Frustum = zx_import("ziran/gdx/vector3", "Frustum");
  zx_set(api, "Frustum", v_Frustum);
  zxv_export("Frustum", v_Frustum);
  Value v_OrientedBoundingBox = zx_import("ziran/gdx/vector3", "OrientedBoundingBox");
  zx_set(api, "OrientedBoundingBox", v_OrientedBoundingBox);
  zxv_export("OrientedBoundingBox", v_OrientedBoundingBox);
  Value v_Plane = zx_import("ziran/gdx/vector3", "Plane");
  zx_set(api, "Plane", v_Plane);
  zxv_export("Plane", v_Plane);
  Value v_PointLight = zx_import("ziran/gdx/vector3", "PointLight");
  zx_set(api, "PointLight", v_PointLight);
  zxv_export("PointLight", v_PointLight);
  Value v_Ray = zx_import("ziran/gdx/vector3", "Ray");
  zx_set(api, "Ray", v_Ray);
  zxv_export("Ray", v_Ray);
  Value v_Segment = zx_import("ziran/gdx/vector3", "Segment");
  zx_set(api, "Segment", v_Segment);
  zxv_export("Segment", v_Segment);
  Value v_Sphere = zx_import("ziran/gdx/vector3", "Sphere");
  zx_set(api, "Sphere", v_Sphere);
  zxv_export("Sphere", v_Sphere);
  Value v_SphericalHarmonics = zx_import("ziran/gdx/vector3", "SphericalHarmonics");
  zx_set(api, "SphericalHarmonics", v_SphericalHarmonics);
  zxv_export("SphericalHarmonics", v_SphericalHarmonics);
  Value v_SpotLight = zx_import("ziran/gdx/vector3", "SpotLight");
  zx_set(api, "SpotLight", v_SpotLight);
  zxv_export("SpotLight", v_SpotLight);
  Value v_Vector3 = zx_import("ziran/gdx/vector3", "Vector3");
  zx_set(api, "Vector3", v_Vector3);
  zxv_export("Vector3", v_Vector3);
  Value v_Vector4 = zx_import("ziran/gdx/vector3", "Vector4");
  zx_set(api, "Vector4", v_Vector4);
  zxv_export("Vector4", v_Vector4);
  zxv_export("Library", api);
}
