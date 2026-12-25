import { print } from "ziran";
import { createWorkbook } from "ziran/spreadsheet/workbook";

export function main() {
  const book = createWorkbook()!;
  book.setCell(0, 0, 0, "41");
  book.setCell(0, 0, 1, "=A1+1");
  book.evaluate();
  print(book.cellValue(0, 0, 1));
  print(book.cellDisplay(0, 0, 1));
  print(book.csvText(0));
  book.free();
}
