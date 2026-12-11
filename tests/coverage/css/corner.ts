type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?
];
export const cases: Case[] = [];
const physical = ["top-left", "top-right", "bottom-right", "bottom-left"];
const logical = ["start-start", "start-end", "end-start", "end-end"];
const singles = [...physical, ...logical];
const pairs = [
  "top",
  "right",
  "bottom",
  "left",
  "block-start",
  "block-end",
  "inline-start",
  "inline-end"
];
const orders = [
  [0, 1],
  [1, 2],
  [3, 2],
  [0, 3],
  [0, 1],
  [3, 2],
  [0, 3],
  [1, 2]
];
const cornerFor = (name: string) =>
  physical.indexOf(name) >= 0
    ? physical.indexOf(name)
    : [0, 1, 3, 2][logical.indexOf(name)];
const targets = (name: string) =>
  !name
    ? [0, 1, 2, 3]
    : singles.includes(name)
      ? [cornerFor(name)]
      : orders[pairs.indexOf(name)];
const pixel = 0xff123456;
for (const name of ["", ...singles, ...pairs]) {
  for (const shapeOnly of [false, true]) {
    const property = "corner" + (name ? "-" + name : "") + (shapeOnly ? "-shape" : "");
    const selected = targets(name);
    const shapes = [1, 1, 1, 1];
    selected.forEach((i) => (shapes[i] = 0));
    const radii = Array(8).fill(shapeOnly ? 20 : 0);
    if (!shapeOnly) {
      selected.forEach((i) => radii.splice(2 * i, 2, 20, 20));
    }
    const pixels = Array.from({ length: 4 }, (_, i) =>
      radii[2 * i] ? [0, shapes[i] === 0 ? 0 : pixel, pixel] : [pixel, pixel, pixel]
    ).flat();
    const css =
      "background-color:#123456;" +
      (shapeOnly ? "border-radius:20px;" : "") +
      property +
      ":bevel" +
      (shapeOnly ? "" : " 20px");
    cases.push([
      property,
      "properties/" + property,
      css,
      { corner_shapes: shapes, border_radii: radii, corner_pixels: pixels }
    ]);
    cases.push([
      property + "-rollback",
      "properties/" + property,
      css + ";" + property + ":bevel mystery",
      { corner_shapes: shapes, border_radii: radii }
    ]);
  }
}
for (const [shape, k] of [
  ["bevel", 0],
  ["round", 1],
  ["squircle", 2],
  ["square", 1000000],
  ["superellipse(3)", 3],
  ["superellipse(calc(1 + 1))", 2],
  ["superellipse(infinity)", 1000000]
] as const) {
  cases.push([
    "corner-value-" + shape,
    "types/corner-shape-value",
    "border-radius:20px;corner-shape:" + shape,
    { corner_shapes: Array(4).fill(k) }
  ]);
}
cases.push([
  "corner-function",
  "functions/superellipse()",
  "border-radius:20px;corner-shape:superellipse(2)",
  { corner_shapes: [2, 2, 2, 2] }
]);
cases.push([
  "corner-list",
  "properties/corner-shape",
  "corner-shape:bevel round squircle square",
  { corner_shapes: [0, 1, 2, 1000000] }
]);
cases.push([
  "corner-three",
  "properties/corner-shape",
  "corner-shape:bevel round squircle",
  { corner_shapes: [0, 1, 2, 1] }
]);
cases.push([
  "corner-shorthand-reset",
  "properties/corner",
  "corner:square 20px;corner:10px",
  { corner_shapes: [1, 1, 1, 1], border_radii: Array(8).fill(10) }
]);
cases.push([
  "corner-only-shape",
  "properties/corner",
  "corner:20px;corner:bevel",
  { corner_shapes: [0, 0, 0, 0], border_radii: Array(8).fill(0) }
]);
cases.push([
  "corner-slash",
  "properties/corner",
  "corner:bevel 20px / 10px",
  { corner_shapes: [0, 0, 0, 0], border_radii: [20, 10, 20, 10, 20, 10, 20, 10] }
]);
for (const bad of [
  "scoop",
  "notch",
  "superellipse(-1)",
  "superellipse(1px)",
  "bevel round squircle square round",
  "bevel 10px round 20px"
]) {
  cases.push([
    "corner-invalid-" + bad,
    "properties/corner",
    "corner:square 20px;corner:" + bad,
    {
      corner_shapes: [1000000, 1000000, 1000000, 1000000],
      border_radii: Array(8).fill(20)
    }
  ]);
}
cases.push([
  "corner-inherit-logical",
  "properties/corner-start-start",
  "main{direction:rtl;corner-start-start:bevel 20px}#target{direction:ltr;corner-start-start:inherit}",
  { corner_shapes: [0, 1, 1, 1], border_radii: [20, 20, 0, 0, 0, 0, 0, 0] },
  "sheet"
]);
