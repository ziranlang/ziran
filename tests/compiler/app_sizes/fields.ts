// Fields with the names of methods that lists and texts have. Only a value that can be a
// list needs those methods.
import { print } from "ziran";

interface Row {
  at: number;
  map: string;
  keys?: string[];
  next?: Row;
}

function show(rows: Row[]) {
  for (const { at, map } of rows) {
    print(at, map);
  }
  rows[0].at += 1;
  print(rows[0].at, rows[0].next?.at, rows[0].keys === undefined);
}

show([{ at: 1, map: "x", next: { at: 5, map: "y" } }]);
