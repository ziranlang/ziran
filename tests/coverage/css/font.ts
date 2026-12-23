type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?
];
export const cases: Case[] = [];
for (const [type, family, want] of [
  ["properties/font-family", '"DejaVu Sans", serif', ["DejaVu Sans", "serif"]],
  ["types/font-family-name", '"A, B", monospace', ["A, B", "monospace"]],
  ["types/family-name", "DejaVu Sans,serif", ["DejaVu Sans", "serif"]],
  ["types/generic-family", "serif", ["serif"]],
  ["types/generic-font-family", "monospace", ["monospace"]],
  ["types/generic-font-complete", "sans-serif", ["sans-serif"]],
  ["types/generic-font-incomplete", "ui-sans-serif", ["ui-sans-serif"]],
  ["types/custom-ident", "Example Face", ["Example Face"]],
  ["types/ident", "Example", ["Example"]],
  ["types/identifier", "Example", ["Example"]],
  ["types/string", '"Quoted Face"', ["Quoted Face"]]
] as [string, string, string[]][]) {
  cases.push(["font-" + type, type, "font-family:" + family, { font_families: want }]);
  cases.push([
    "font-rollback-" + type,
    type,
    "font-family:" + family + ";font-family:serif bogus",
    { font_families: want }
  ]);
}
cases.push([
  "font-shorthand",
  "properties/font",
  'font:italic bold 20px/1.5 "DejaVu Sans",serif',
  {
    size: 20,
    weight: 70,
    italic: 1,
    line_height: 1.5,
    line_height_relative: 1,
    font_families: ["DejaVu Sans", "serif"]
  }
]);
cases.push([
  "font-shorthand-weight",
  "properties/font",
  "font:100 18px monospace",
  { size: 18, weight: 10, font_families: ["monospace"] }
]);
cases.push([
  "font-shorthand-reset",
  "properties/font",
  "font:italic bold 20px/2 serif;font:16px monospace",
  { size: 16, weight: 40, italic: 0, line_height: -1, font_families: ["monospace"] }
]);
cases.push([
  "font-size-absolute",
  "types/absolute-size",
  "font-size:large",
  { size: 18 }
]);
cases.push([
  "font-size-relative",
  "types/relative-size",
  "font-size:larger",
  { size: 19.2 }
]);
for (const [keyword, n] of [
  ["xx-small", 9],
  ["x-small", 10],
  ["small", 13],
  ["medium", 16],
  ["large", 18],
  ["x-large", 24],
  ["xx-large", 32],
  ["xxx-large", 48]
] as const) {
  cases.push([
    "font-absolute-" + keyword,
    "properties/font-size",
    "font-size:" + keyword,
    { size: n }
  ]);
}
cases.push([
  "font-em-order",
  "properties/font",
  "width:2em;font:20px serif",
  { size: 20, width: 40 }
]);
cases.push([
  "font-keyword-em-order",
  "properties/font-size",
  "width:2em;font-size:large",
  { size: 18, width: 36 }
]);
cases.push([
  "font-parent-relative",
  "types/relative-size",
  "main{font-size:20px}#target{font-size:larger}",
  { size: 24 },
  "sheet"
]);
cases.push([
  "font-inherited-family",
  "properties/font-family",
  "main{font-family:serif}#target{font-family:inherit}",
  { font_families: ["serif"] },
  "sheet"
]);
for (const bad of [
  "small-caps 20px serif",
  "condensed 20px serif",
  "20px/2",
  "bold bold 20px serif",
  "20px serif,",
  "20px initial",
  "20px/ -1 serif"
]) {
  cases.push([
    "font-bad-" + bad,
    "properties/font",
    "font:16px monospace;font:" + bad,
    { size: 16, font_families: ["monospace"], weight: 40, italic: 0 }
  ]);
}

cases.push([
  "font-invalid-em-rollback",
  "properties/font",
  "width:2em;font:20px serif;font:bogus",
  { size: 20, width: 40 }
]);
cases.push([
  "font-invalid-important-em",
  "properties/font",
  "width:2em;font:20px serif;font:bogus!important",
  { size: 20, width: 40 }
]);

for (const keyword of ["initial", "unset"]) {
  cases.push([
    "font-normal-" + keyword,
    "properties/font",
    "font:20px/2 serif;font:" + keyword,
    { line_height: -1, line_height_relative: 0 }
  ]);
}
cases.push([
  "font-inherit-normal-line-height",
  "properties/font",
  "main{font-size:20px}#target{font:inherit}",
  { size: 20, line_height: -1 },
  "sheet"
]);
cases.push([
  "font-inherit-zero-line-height",
  "properties/font",
  "main{line-height:0}#target{font:inherit}",
  { line_height: 0, line_height_relative: 1 },
  "sheet"
]);
cases.push([
  "font-explicit-normal-line-height",
  "properties/font",
  "font:20px/normal serif",
  { line_height: -1, line_height_relative: 0 }
]);
