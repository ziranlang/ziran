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
  Value v_BlendMode = zx_import("ziran/gdx/contracts", "BlendMode");
  zx_set(api, "BlendMode", v_BlendMode);
  zxv_export("BlendMode", v_BlendMode);
  Value v_Cell = zx_import("ziran/gdx/contracts", "Cell");
  zx_set(api, "Cell", v_Cell);
  zxv_export("Cell", v_Cell);
  Value v_CubemapSide = zx_import("ziran/gdx/contracts", "CubemapSide");
  zx_set(api, "CubemapSide", v_CubemapSide);
  zxv_export("CubemapSide", v_CubemapSide);
  Value v_Format = zx_import("ziran/gdx/contracts", "Format");
  zx_set(api, "Format", v_Format);
  zxv_export("Format", v_Format);
  Value v_Gdx2DPixmap = zx_import("ziran/gdx/contracts", "Gdx2DPixmap");
  zx_set(api, "Gdx2DPixmap", v_Gdx2DPixmap);
  zxv_export("Gdx2DPixmap", v_Gdx2DPixmap);
  Value v_HttpStatus = zx_import("ziran/gdx/contracts", "HttpStatus");
  zx_set(api, "HttpStatus", v_HttpStatus);
  zxv_export("HttpStatus", v_HttpStatus);
  Value v_ImageFormat = zx_import("ziran/gdx/contracts", "ImageFormat");
  zx_set(api, "ImageFormat", v_ImageFormat);
  zxv_export("ImageFormat", v_ImageFormat);
  Value v_Justify = zx_import("ziran/gdx/contracts", "Justify");
  zx_set(api, "Justify", v_Justify);
  zxv_export("Justify", v_Justify);
  Value v_Keys = zx_import("ziran/gdx/contracts", "Keys");
  zx_set(api, "Keys", v_Keys);
  zxv_export("Keys", v_Keys);
  Value v_MapGroupLayer = zx_import("ziran/gdx/contracts", "MapGroupLayer");
  zx_set(api, "MapGroupLayer", v_MapGroupLayer);
  zxv_export("MapGroupLayer", v_MapGroupLayer);
  Value v_MapLayer = zx_import("ziran/gdx/contracts", "MapLayer");
  zx_set(api, "MapLayer", v_MapLayer);
  zxv_export("MapLayer", v_MapLayer);
  Value v_MapObject = zx_import("ziran/gdx/contracts", "MapObject");
  zx_set(api, "MapObject", v_MapObject);
  zxv_export("MapObject", v_MapObject);
  Value v_OutputType = zx_import("ziran/gdx/contracts", "OutputType");
  zx_set(api, "OutputType", v_OutputType);
  zxv_export("OutputType", v_OutputType);
  Value v_ShapeType = zx_import("ziran/gdx/contracts", "ShapeType");
  zx_set(api, "ShapeType", v_ShapeType);
  zxv_export("ShapeType", v_ShapeType);
  Value v_StaticTiledMapTile = zx_import("ziran/gdx/contracts", "StaticTiledMapTile");
  zx_set(api, "StaticTiledMapTile", v_StaticTiledMapTile);
  zxv_export("StaticTiledMapTile", v_StaticTiledMapTile);
  Value v_TextureFilter = zx_import("ziran/gdx/contracts", "TextureFilter");
  zx_set(api, "TextureFilter", v_TextureFilter);
  zxv_export("TextureFilter", v_TextureFilter);
  Value v_TextureRegion = zx_import("ziran/gdx/contracts", "TextureRegion");
  zx_set(api, "TextureRegion", v_TextureRegion);
  zxv_export("TextureRegion", v_TextureRegion);
  Value v_TextureWrap = zx_import("ziran/gdx/contracts", "TextureWrap");
  zx_set(api, "TextureWrap", v_TextureWrap);
  zxv_export("TextureWrap", v_TextureWrap);
  Value v_TiledMapTileLayer = zx_import("ziran/gdx/contracts", "TiledMapTileLayer");
  zx_set(api, "TiledMapTileLayer", v_TiledMapTileLayer);
  zxv_export("TiledMapTileLayer", v_TiledMapTileLayer);
  Value v_Touchable = zx_import("ziran/gdx/contracts", "Touchable");
  zx_set(api, "Touchable", v_Touchable);
  zxv_export("Touchable", v_Touchable);
  zxv_export("Library", api);
}
