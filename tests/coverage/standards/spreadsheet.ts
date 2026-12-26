// Exercise the public SDK service. Export starts with a new document so no
// input XML, original archive or precomputed cell can survive a round trip.
import { print } from "ziran";
import { openWorkbook, createWorkbook } from "ziran/gnumeric/workbook";
import { argv } from "ziran/process/process";

import { openWorkbook as openPortable } from "ziran/spreadsheet/workbook";
import { readFileSync } from "ziran/process/fs";

function read(book: ReturnType<typeof openWorkbook> | ReturnType<typeof openPortable>) {
  if (!book) {
    return null;
  }
  try {
    book.evaluate();
    const sheets: string[] = [];
    for (let i = 0; i < book.sheetCount(); i++) {
      sheets.push(book.sheetName(i));
    }
    const merge = book.cellMerge(0, 1, 0);
    return {
      sheets,
      text: book.cellText(0, 0, 0),
      number: book.cellText(0, 0, 1),
      decimals: book.cellDisplay(0, 0, 1),
      formula: [book.cellText(0, 0, 2), book.cellDisplay(0, 0, 2)],
      boolean: book.cellText(0, 0, 3),
      sparse: [book.cellText(0, 0, 4), book.cellText(0, 0, 5), book.cellText(0, 0, 6)],
      bold: [!!book.cellStyle(0, 0, 0)?.bold, !!book.cellStyle(0, 0, 1)?.bold],
      merged: merge && [merge.startRow, merge.startCol, merge.endRow, merge.endCol],
      hidden: [book.rowHidden(0, 1), book.rowHidden(0, 2)],
      second: sheets.length > 1 ? book.cellText(1, 0, 0) : null
    };
  } finally {
    book.free();
  }
}

function write(path: string) {
  const book = createWorkbook();
  if (!book) {
    throw new Error("Unable to create the export document");
  }
  try {
    if (
      !book.renameSheet(0, "Costs & Tax") ||
      !book.addSheet("Notes") ||
      !book.setCell(0, 0, 0, "Café & <tea> 😀") ||
      !book.setCell(0, 0, 1, "12") ||
      !book.setCell(0, 0, 2, "=B1*2") ||
      !book.setCell(0, 0, 3, "TRUE") ||
      !book.setCell(0, 0, 6, "tail") ||
      !book.setCell(0, 1, 0, "joined") ||
      !book.setCell(0, 2, 0, "hidden") ||
      !book.setCell(1, 0, 0, "Other sheet") ||
      !book.styleRange(0, 0, 0, 0, 0, 0xffffffff, 0x000000ff, true) ||
      !book.formatRange(0, 0, 1, 0, 1, 521) || // Two decimal places
      !book.formatRange(0, 1, 0, 1, 1, 513) || // Merge A2:B2
      !book.setRowsHidden(0, 2, 2, true)
    ) {
      throw new Error("Unable to prepare the export document");
    }
    book.evaluate();
    return book.save(path);
  } finally {
    book.free();
  }
}

export function main() {
  const args = argv();
  const observed = read(openWorkbook(args[1]));
  const portable = [];
  if (args.length > 3) {
    for (let i = 1; i < args.length; i++) {
      if (i !== 2) {
        portable.push(read(openPortable(readFileSync(args[i]), args[i])));
      }
    }
  }
  const saved = write(args[2]);
  const reopened =
    saved && args[2].endsWith(".xlsx")
      ? read(openPortable(readFileSync(args[2]), args[2]))
      : null;
  print(JSON.stringify({ observed, portable, saved, reopened }));
}
