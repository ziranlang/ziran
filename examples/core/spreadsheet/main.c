#include <zx.h>

int main(void) {
  Value create = zx_import("ziran/spreadsheet/workbook.c", "createWorkbook");
  Value book = zx_call(create);
  zx_method(book, "setCell", 0, 0, 0, "41");
  zx_method(book, "setCell", 0, 0, 1, "=A1+1");
  zx_method(book, "evaluate");
  zxv_print(zx_method(book, "cellValue", 0, 0, 1));
  zxv_print(zx_method(book, "cellDisplay", 0, 0, 1));
  zxv_print(zx_method(book, "csvText", 0));
  zx_method(book, "free");
  return 0;
}
