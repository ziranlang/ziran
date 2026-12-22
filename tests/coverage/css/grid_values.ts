type Case = readonly [string, string, string, Record<string, unknown>];
export const styleCases: Case[] = [];

function value(
  id: string,
  property: string,
  text: string,
  expected: Record<string, unknown>
) {
  styleCases.push([
    "grid-style-" + id,
    "properties/" + property,
    property + ":" + text,
    expected
  ]);
}

value("columns", "grid-template-columns", "repeat(3,minmax(0,1fr))", {
  grid_columns: 3
});
value("rows", "grid-template-rows", "20px 1fr", { grid_rows: 2 });
value("auto-columns", "grid-auto-columns", "10px 2fr", { auto_columns: 2 });
value("auto-rows", "grid-auto-rows", "minmax(20px,auto)", { auto_rows: 1 });
value("template", "grid-template", "20px 30px / repeat(3,1fr)", {
  grid_columns: 3,
  grid_rows: 2
});
value("shorthand", "grid", "20px / 1fr 2fr", {
  grid_columns: 2,
  grid_rows: 1,
  grid_flow: 0
});
value("flow", "grid-auto-flow", "column dense", { grid_flow: 3 });
value("dense", "grid-auto-flow", "dense", { grid_flow: 2 });
value("row-flow", "grid-auto-flow", "row", { grid_flow: 0 });
value("column", "grid-column", "2 / span 3", { grid_column_lines: [2, 131] });
value("row", "grid-row", "span 2 / 4", { grid_row_lines: [130, 4] });
value("area", "grid-area", "2 / 3 / 4 / 5", {
  grid_row_lines: [2, 4],
  grid_column_lines: [3, 5]
});
for (const [property, field, slot] of [
  ["grid-column-start", "grid_column_lines", 0],
  ["grid-column-end", "grid_column_lines", 1],
  ["grid-row-start", "grid_row_lines", 0],
  ["grid-row-end", "grid_row_lines", 1]
] as const) {
  const line = [0, 0];
  line[slot] = 3;
  value(property, property, "3", { [field]: line });
}
value("negative-line", "grid-column", "1 / -1", { grid_column_lines: [1, -1] });
value("justify-items", "justify-items", "end", { grid_justify_items: 3 });
value("justify-self", "justify-self", "start", { grid_justify_self: 1 });
value("place-items", "place-items", "center end", { align: 1, grid_justify_items: 3 });
value("place-self", "place-self", "end center", {
  grid_align_self: 2,
  grid_justify_self: 2
});
value("none", "grid-template", "none", { grid_columns: 0, grid_rows: 0 });
styleCases.push([
  "grid-line-grammar",
  "types/grid-line for grid-column-end,grid-column-start,grid-row-end,grid-row-start",
  "grid-column-start:2 span",
  { grid_column_lines: [130, 0] }
]);
for (const [id, property, text] of [
  ["zero", "grid-column", "0"],
  ["negative-span", "grid-row", "span -1"],
  ["too-small", "grid-row", "-66"],
  ["too-large", "grid-column", "66"],
  ["too-large-span", "grid-row", "span 65"],
  ["double-span", "grid-column", "span span 2"],
  ["extra-slash", "grid-column", "1 / 2 / 3"],
  ["extra-area", "grid-area", "1/2/3/4/5"],
  ["auto-repeat", "grid-auto-columns", "repeat(2,1fr)"],
  ["auto-none", "grid-auto-rows", "none"],
  ["flow-duplicate", "grid-auto-flow", "row column"],
  ["flow-empty", "grid-auto-flow", ""],
  ["flow-garbage", "grid-auto-flow", "dense garbage"],
  ["align-garbage", "justify-self", "stretch center"]
]) {
  styleCases.push([
    "grid-invalid-" + id,
    "properties/" + property,
    property + ":" + text,
    {
      grid_column_lines: [0, 0],
      grid_row_lines: [0, 0],
      auto_columns: 0,
      auto_rows: 0,
      grid_flow: 0,
      grid_justify_self: 0
    }
  ]);
}
styleCases.push([
  "grid-atomic-tracks",
  "properties/grid-template",
  "grid-template-columns:10px;grid-template-rows:20px;grid-template:30px / invalid",
  { grid_columns: 1, grid_rows: 1 }
]);
styleCases.push([
  "grid-reset-shorthand",
  "properties/grid",
  "grid-auto-flow:column dense;grid-auto-rows:30px;grid:auto / 1fr",
  { grid_columns: 1, grid_rows: 1, auto_rows: 0, grid_flow: 0 }
]);

value("gap-pair", "gap", "7px 11px", { grid_row_gap: 7, grid_column_gap: 11 });
value("gap-math", "column-gap", "calc(3px + 2px)", { grid_column_gap: 5 });
value("normal-gap", "row-gap", "normal", { grid_row_gap: 0 });
value("order", "order", "-3", { grid_order: -3 });

value("gap-invalid-function", "gap", "minmax(7px,7px)", {
  grid_row_gap: 0,
  grid_column_gap: 0
});
value("gap-invalid-repeat", "gap", "repeat(2,7px)", {
  grid_row_gap: 0,
  grid_column_gap: 0
});
value("gap-normal-pair", "gap", "normal 8px", { grid_row_gap: 0, grid_column_gap: 8 });
