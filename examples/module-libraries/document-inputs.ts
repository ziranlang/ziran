import { createWorkbook } from "../../modules/gnumeric/workbook";

// Recalculate the portable document's cell snapshot with a native Gnumeric workbook.
export function calculations() {
  return {
    calculate(names: string[], cells: [number, number, number, string][]) {
      const book = createWorkbook();
      if (!book) {
        throw new Error("Cannot create Gnumeric workbook");
      }
      try {
        for (let i = 0; i < names.length; i++) {
          if (i === 0 && names[i] === book.sheetName(0)) {
            continue;
          }
          if (!(i === 0 ? book.renameSheet(0, names[i]) : book.addSheet(names[i]))) {
            throw new Error("Cannot create sheet");
          }
        }
        for (const cell of cells) {
          if (!book.setCell(cell[0], cell[1], cell[2], cell[3])) {
            throw new Error("Cannot set cell");
          }
        }
        book.evaluate();
        return cells.map((cell) => book.cellDisplay(cell[0], cell[1], cell[2]));
      } finally {
        book.free();
      }
    }
  };
}
