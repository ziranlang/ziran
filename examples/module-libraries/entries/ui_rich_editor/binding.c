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
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"), "(initial: any) => any");
  Value v_RichEditor =
      zx_import("../../../../modules/ui/rich-editor.tsx", "RichEditor");
  zx_set(api, "RichEditor", v_RichEditor);
  zxv_export("RichEditor", v_RichEditor, "any");
  Value v_richEditorCommand =
      zx_import("../../../../modules/ui/rich-editor.tsx", "richEditorCommand");
  zx_set(api, "richEditorCommand", v_richEditorCommand);
  zxv_export("richEditorCommand", v_richEditorCommand, "any");
  Value v_richEditorHistory =
      zx_import("../../../../modules/ui/rich-editor.tsx", "richEditorHistory");
  zx_set(api, "richEditorHistory", v_richEditorHistory);
  zxv_export("richEditorHistory", v_richEditorHistory, "any");
  Value v_richEditorState =
      zx_import("../../../../modules/ui/rich-editor.tsx", "richEditorState");
  zx_set(api, "richEditorState", v_richEditorState);
  zxv_export("richEditorState", v_richEditorState, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; _cell(initial: any): any; RichEditor: any; "
      "richEditorCommand: any; richEditorHistory: any; richEditorState: any }");
}
