import { print } from "ziran";
import {
  relocate,
  rewriteSheet,
  shiftReferences
} from "../../modules/formula/reference.c";
import { columnName } from "../../modules/formula/reference.ts";

function expect(actual: string, expected: string) {
  if (actual !== expected) {
    throw new Error(actual + " != " + expected);
  }
}

export function main() {
  expect(columnName(16383), "XFD");
  expect(relocate("=$A1+B$1", 2, 1), "=$A3+C$1");
  expect(
    rewriteSheet(`="Tax!A1"+Tax!$A1:B$2`, "Tax", "Tom's 😀"),
    `="Tax!A1"+'Tom''s 😀'!$A1:B$2`
  );
  expect(rewriteSheet("='Tom''s 😀'!A1+B1", "Tom's 😀", null), "=#REF!+B1");
  const edit = { local: false, rows: true, start: 1, count: -2 };
  expect(
    shiftReferences("=Tax!$A$4:A1+Other!B3+B3+Tax!B2", "Tax", edit),
    "=Tax!$A$2:A1+Other!B3+B3+#REF!"
  );
  expect(
    shiftReferences("=A1:A3+A3:A5+A4:A3+A2:A3", "Tax", { ...edit, local: true }),
    "=A1:A1+A2:A3+A2:A2+#REF!"
  );
  expect(
    shiftReferences(`="A1"+$A1+XFD1`, "Tax", {
      local: true,
      rows: false,
      start: 0,
      count: 1
    }),
    `="A1"+$B1+#REF!`
  );
  print("Reference edits OK");
}
