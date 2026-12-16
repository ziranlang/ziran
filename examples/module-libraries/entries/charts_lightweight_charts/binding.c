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
  Value v_BaselineSeries =
      zx_import("../../../../modules/charts/lightweight-charts.ts", "BaselineSeries");
  zx_set(api, "BaselineSeries", v_BaselineSeries);
  zxv_export("BaselineSeries", v_BaselineSeries, "any");
  Value v_CandlestickSeries = zx_import(
      "../../../../modules/charts/lightweight-charts.ts", "CandlestickSeries");
  zx_set(api, "CandlestickSeries", v_CandlestickSeries);
  zxv_export("CandlestickSeries", v_CandlestickSeries, "any");
  Value v_ColorType =
      zx_import("../../../../modules/charts/lightweight-charts.ts", "ColorType");
  zx_set(api, "ColorType", v_ColorType);
  zxv_export("ColorType", v_ColorType, "any");
  Value v_CrosshairMode =
      zx_import("../../../../modules/charts/lightweight-charts.ts", "CrosshairMode");
  zx_set(api, "CrosshairMode", v_CrosshairMode);
  zxv_export("CrosshairMode", v_CrosshairMode, "any");
  Value v_HistogramSeries =
      zx_import("../../../../modules/charts/lightweight-charts.ts", "HistogramSeries");
  zx_set(api, "HistogramSeries", v_HistogramSeries);
  zxv_export("HistogramSeries", v_HistogramSeries, "any");
  Value v_LineSeries =
      zx_import("../../../../modules/charts/lightweight-charts.ts", "LineSeries");
  zx_set(api, "LineSeries", v_LineSeries);
  zxv_export("LineSeries", v_LineSeries, "any");
  Value v_LineStyle =
      zx_import("../../../../modules/charts/lightweight-charts.ts", "LineStyle");
  zx_set(api, "LineStyle", v_LineStyle);
  zxv_export("LineStyle", v_LineStyle, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; BaselineSeries: any; "
             "CandlestickSeries: any; ColorType: any; CrosshairMode: any; "
             "HistogramSeries: any; LineSeries: any; LineStyle: any }");
}
