type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?
];
export const cases: Case[] = [];
const radii = (pairs: Record<number, number[]>) => {
  const result = Array(8).fill(0);
  for (const [corner, values] of Object.entries(pairs)) {
    result.splice(+corner * 2, 2, ...values);
  }
  return result;
};
const test = (
  id: string,
  feature: string,
  css: string,
  expected: Record<string, unknown>
) => cases.push(["border-" + id, feature, css, expected]);
const physical = ["top-left", "top-right", "bottom-right", "bottom-left"];
for (const [i, name] of physical.entries()) {
  test(
    name,
    "properties/border-" + name + "-radius",
    `border-${name}-radius:20px 10px`,
    { border_radii: radii({ [i]: [20, 10] }) }
  );
  test(
    name + "-percent",
    "properties/border-" + name + "-radius",
    `border-${name}-radius:20% 25%`,
    { border_radii: radii({ [i]: [20, 20] }) }
  );
  test(
    name + "-invalid",
    "properties/border-" + name + "-radius",
    `border-${name}-radius:20px 10px;border-${name}-radius:-1px`,
    { border_radii: radii({ [i]: [20, 10] }) }
  );
}
const logical = ["start-start", "start-end", "end-start", "end-end"];
const corners = (mode: number, rtl: boolean) => {
  const edge = (axis: boolean, end: boolean) => {
    const first = axis
      ? !mode
        ? 0
        : mode === 1 || mode === 3
          ? 1
          : 3
      : !mode
        ? rtl
          ? 1
          : 3
        : rtl !== (mode === 4)
          ? 2
          : 0;
    return end ? (first + 2) % 4 : first;
  };
  const corner = (a: number, b: number) =>
    a + b === 3 ? (a === 0 || b === 0 ? 0 : 2) : a + b === 1 ? 1 : 3;
  return [0, 1, 2, 3].map((i) => corner(edge(true, i >= 2), edge(false, !!(i % 2))));
};
for (const [mode, writing] of [
  "horizontal-tb",
  "vertical-rl",
  "vertical-lr",
  "sideways-rl",
  "sideways-lr"
].entries()) {
  for (const rtl of [false, true]) {
    for (const [i, name] of logical.entries()) {
      test(
        name + "-" + mode + "-" + rtl,
        "properties/border-" + name + "-radius",
        `writing-mode:${writing};direction:${rtl ? "rtl" : "ltr"};border-${name}-radius:20px 10px`,
        { border_radii: radii({ [corners(mode, rtl)[i]]: [20, 10] }) }
      );
    }
  }
}
const pairNames = [
  "top",
  "right",
  "bottom",
  "left",
  "block-start",
  "block-end",
  "inline-start",
  "inline-end"
];
const pairs = [
  [0, 1],
  [1, 2],
  [3, 2],
  [0, 3],
  [0, 1],
  [3, 2],
  [0, 3],
  [1, 2]
];
for (const [i, name] of pairNames.entries()) {
  const [a, b] = pairs[i];
  test(
    name + "-pair",
    "properties/border-" + name + "-radius",
    `border-${name}-radius:10px 20px / 5px 15px`,
    { border_radii: radii({ [a]: [10, 5], [b]: [20, 15] }) }
  );
  test(
    name + "-pair-round",
    "properties/border-" + name + "-radius",
    `border-${name}-radius:10px 20px`,
    { border_radii: radii({ [a]: [10, 10], [b]: [20, 20] }) }
  );
}
test(
  "four-axis",
  "properties/border-radius",
  "border-radius:10px 20px 30px 40px / 5px 10px 15px 20px",
  { border_radii: [10, 5, 20, 10, 30, 15, 40, 20] }
);
test("circle-exact", "properties/border-radius", "border-radius:99px", {
  small_box_radius: 14
});
test("fractional-radius", "properties/border-radius", "border-radius:13.75px", {
  small_box_radius: 13.75
});
test("overlap", "properties/border-radius", "border-radius:100px / 80px", {
  border_radii: Array(4).fill([50, 40]).flat()
});
test(
  "shorthand-after-corner",
  "properties/border-radius",
  "border-top-left-radius:30px 40px;border-radius:10px",
  { border_radii: Array(8).fill(10) }
);
test("radius-grammar", "types/border-radius", "border-top-left-radius:20px / 10px", {
  border_radii: radii({ 0: [20, 10] })
});
test(
  "radius-slash-grammar",
  "types/slash-separated-border-radius-syntax",
  "border-top-right-radius:20px / 10px",
  { border_radii: radii({ 1: [20, 10] }) }
);
test(
  "radius-legacy-grammar",
  "types/legacy-border-radius-syntax",
  "border-bottom-left-radius:20px 10px",
  { border_radii: radii({ 3: [20, 10] }) }
);
const patterns = [
  "none",
  "hidden",
  "dotted",
  "dashed",
  "solid",
  "double",
  "groove",
  "ridge",
  "inset",
  "outset"
];
for (const [i, name] of patterns.entries()) {
  test(
    "style-" + name,
    "properties/border-style",
    `border-width:9px;border-color:#123456;border-style:${name}`,
    {
      border_styles: Array(4).fill(i),
      border_paint_widths: Array(4).fill(i < 2 ? 0 : 9)
    }
  );
}
test(
  "style-four",
  "properties/border-style",
  "border-style:solid dashed double dotted",
  { border_styles: [4, 3, 5, 2] }
);
for (const [i, name] of ["top", "right", "bottom", "left"].entries()) {
  const styles = [0, 0, 0, 0];
  styles[i] = 3;
  test(
    "style-" + name,
    "properties/border-" + name + "-style",
    `border-${name}-style:dashed`,
    { border_styles: styles }
  );
}
const logicalStyles = [
  "block-start",
  "block-end",
  "inline-start",
  "inline-end",
  "block",
  "inline"
];
for (const [i, name] of logicalStyles.entries()) {
  const styles = [0, 0, 0, 0];
  for (const side of [[0], [2], [3], [1], [0, 2], [3, 1]][i]) {
    styles[side] = 4;
  }
  test(
    "style-" + name,
    "properties/border-" + name + "-style",
    `border-${name}-style:solid`,
    { border_styles: styles }
  );
}
test(
  "logical-styles-pair",
  "properties/border-block-style",
  "writing-mode:vertical-rl;border-block-style:dashed double",
  { border_styles: [0, 3, 0, 5] }
);
test(
  "styles-invalid",
  "properties/border-style",
  "border-style:solid;border-style:solid mystery",
  { border_styles: [4, 4, 4, 4] }
);
test(
  "width-keywords",
  "properties/border-width",
  "border-width:thin medium thick 7px;border-style:solid",
  { border_paint_widths: [1, 3, 5, 7] }
);
test("shorthand-pattern", "properties/border", "border:9px double #123456", {
  border_styles: [5, 5, 5, 5],
  border_paint_widths: [9, 9, 9, 9]
});
test("double-pixels", "properties/border-style", "border:9px double #123456", {
  border_pixels: [0xff123456, 0xff123456, 0, 0xff123456, 0, 0xff123456, 0xff123456, 0]
});
test("none-pixels", "properties/border-style", "border:9px none #123456", {
  border_pixels: Array(8).fill(0)
});
test(
  "round-pixels",
  "properties/border-top-left-radius",
  "background-color:#123456;border-top-left-radius:20px",
  {
    // The arc covers 4.03% of pixel (5, 5). The four filtered samples give
    // alpha 13/255 there. The corner stays clear and the straight edge opaque.
    border_pixels: [
      0, 0xff123456, 0x0d123456, 0xff123456, 0xff123456, 0xff123456, 0xff123456,
      0xff123456
    ]
  }
);

cases.push([
  "border-inherit-logical-styles",
  "properties/border-inline-style",
  "main{direction:rtl;border-inline-style:dashed double}#target{direction:ltr;border-inline-style:inherit}",
  { border_styles: [0, 5, 0, 3] },
  "sheet"
]);
cases.push([
  "border-inherit-logical-radius",
  "properties/border-start-start-radius",
  "main{writing-mode:vertical-rl;border-start-start-radius:20px 10px}#target{writing-mode:horizontal-tb;border-start-start-radius:inherit}",
  { border_radii: [20, 10, 0, 0, 0, 0, 0, 0] },
  "sheet"
]);
test(
  "late-current-color",
  "properties/border",
  "border:9px solid currentColor;color:#123456",
  {
    border_pixels: [
      0xff123456, 0xff123456, 0xff123456, 0xff123456, 0xff123456, 0xff123456,
      0xff123456, 0
    ]
  }
);
test(
  "late-implicit-current-color",
  "properties/border-top",
  "border:9px solid red;border-top:9px solid;color:#123456",
  {
    border_pixels: [
      0xff4d2741, 0xff123456, 0xff4d2741, 0xff123456, 0xff123456, 0xff123456,
      0xffff0000, 0
    ]
  }
);
test(
  "color-overrides-current",
  "properties/border-color",
  "border:9px solid currentcolor;border-color:#123456;color:red",
  {
    border_pixels: [
      0xff123456, 0xff123456, 0xff123456, 0xff123456, 0xff123456, 0xff123456,
      0xff123456, 0
    ]
  }
);
