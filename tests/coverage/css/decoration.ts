type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?
];
export const cases: Case[] = [];
const red = 0xffff0000;
for (const [property, value, expected] of [
  ["outline-width", "4px", { outline: 4, outline_rect: [-4, -4, 108, 88] }],
  [
    "outline-style",
    "solid",
    { outline: 3, outline_style: 4, outline_pixels: [red, red, 0, red] }
  ],
  [
    "outline-color",
    "red",
    { outline_color: 0xff0000, outline_pixels: [red, red, 0, red] }
  ]
] as [string, string, Record<string, unknown>][]) {
  const base =
    property === "outline-width"
      ? "outline:1px solid red;"
      : property === "outline-color"
        ? "outline:3px solid blue;"
        : "color:red;";
  const css = base + property + ":" + value;
  cases.push([property, "properties/" + property, css, expected]);
  cases.push([
    property + "-rollback",
    "properties/" + property,
    css + ";" + property + ":mystery",
    expected
  ]);
}
for (const [value, width] of [
  ["thin", 1],
  ["medium", 3],
  ["thick", 5]
] as const) {
  cases.push([
    "outline-" + value,
    "properties/outline-width",
    "outline-style:solid;outline-width:" + value,
    { outline: width }
  ]);
}
cases.push([
  "outline-offset-paint",
  "properties/outline-offset",
  "outline:4px solid red;outline-offset:2px",
  { outline_rect: [-6, -6, 112, 92], outline_pixels: [red, red, 0, red] }
]);
cases.push([
  "outline-none-paint",
  "properties/outline-style",
  "outline:4px solid red;outline-style:none",
  { outline: 0, outline_rect: [0, 0, 0, 0], outline_pixels: [0, 0, 0, 0] }
]);
cases.push([
  "outline-style-reset",
  "properties/outline-style",
  "outline:4px solid red;outline-style:initial",
  { outline: 0 }
]);
cases.push([
  "outline-width-reset",
  "properties/outline-width",
  "outline:4px solid red;outline-width:initial",
  { outline: 3 }
]);
cases.push([
  "outline-color-reset",
  "properties/outline-color",
  "color:blue;outline:4px solid red;outline-color:initial",
  { outline_color: 255 }
]);
cases.push([
  "outline-color-inherit",
  "properties/outline-color",
  "main{color:red;outline-color:currentcolor}#target{color:blue;outline:3px solid;outline-color:inherit}",
  { outline_color: 0xff0000 },
  "sheet"
]);
cases.push([
  "outline-width-inherit",
  "properties/outline-width",
  "main{outline:7px solid}#target{outline-style:solid;outline-width:inherit}",
  { outline: 7 },
  "sheet"
]);
cases.push([
  "outline-hidden-invalid",
  "properties/outline-style",
  "outline:4px solid red;outline-style:hidden",
  { outline: 4, outline_style: 4 }
]);
const base = "box-shadow:2px 3px 4px 1px red;";
for (const [property, value, expected] of [
  ["box-shadow-color", "blue", [[2, 3, 4, 1, 0xff0000ff]]],
  ["box-shadow-offset", "5px -6px", [[5, -6, 4, 1, red]]],
  ["box-shadow-blur", "8px", [[2, 3, 8, 1, red]]],
  ["box-shadow-spread", "-2px", [[2, 3, 4, -2, red]]]
] as [string, string, number[][]][]) {
  cases.push([
    property,
    "properties/" + property,
    base + property + ":" + value,
    { shadow_layers: expected }
  ]);
  cases.push([
    property + "-rollback",
    "properties/" + property,
    base + property + ":" + value + ";" + property + ":mystery",
    { shadow_layers: expected }
  ]);
}
cases.push([
  "shadow-single-offset",
  "properties/box-shadow-offset",
  "box-shadow-offset:5px;box-shadow-color:blue",
  { shadow_layers: [[5, 5, 0, 0, 0xff0000ff]] }
]);
cases.push([
  "shadow-cycle-lists",
  "properties/box-shadow-color",
  "box-shadow-offset:1px 2px,3px 4px,5px 6px;box-shadow-color:red,blue;box-shadow-blur:2px;box-shadow-spread:1px,2px",
  {
    shadow_layers: [
      [1, 2, 2, 1, red],
      [3, 4, 2, 2, 0xff0000ff],
      [5, 6, 2, 1, red]
    ]
  }
]);
cases.push([
  "shadow-none-offset",
  "properties/box-shadow-offset",
  base + "box-shadow-offset:none",
  { shadow_layers: [] }
]);
cases.push([
  "shadow-alpha-color",
  "properties/box-shadow-color",
  base + "box-shadow-color:rgba(0,128,0,.5)",
  { shadow_layers: [[2, 3, 4, 1, 0x80008000]] }
]);
cases.push([
  "shadow-current-color",
  "properties/box-shadow-color",
  "box-shadow-offset:2px;color:blue;box-shadow-color:currentcolor",
  { shadow_layers: [[2, 2, 0, 0, 0xff0000ff]] }
]);
for (const [property, expected] of [
  ["box-shadow-color", [[2, 3, 4, 1, 0xff0000ff]]],
  ["box-shadow-offset", []],
  ["box-shadow-blur", [[2, 3, 0, 1, red]]],
  ["box-shadow-spread", [[2, 3, 4, 0, red]]]
] as [string, number[][]][]) {
  cases.push([
    property + "-reset",
    "properties/" + property,
    "color:blue;" + base + property + ":initial",
    { shadow_layers: expected }
  ]);
}
cases.push([
  "shadow-negative-blur",
  "properties/box-shadow-blur",
  base + "box-shadow-blur:-1px",
  { shadow_layers: [[2, 3, 4, 1, red]] }
]);
cases.push([
  "shadow-longhand-inherit",
  "properties/box-shadow-offset",
  "main{box-shadow-offset:8px 9px}#target{box-shadow-color:blue;box-shadow-offset:inherit}",
  { shadow_layers: [[8, 9, 0, 0, 0xff0000ff]] },
  "sheet"
]);
cases.push([
  "shadow-color-inherit",
  "properties/box-shadow-color",
  "main{color:red;box-shadow-color:currentcolor}#target{color:blue;box-shadow-offset:2px;box-shadow-color:inherit}",
  { shadow_layers: [[2, 2, 0, 0, red]] },
  "sheet"
]);
// The sixth number stands for a shadow inside its box.
for (const [name, property, css, expected] of [
  [
    "inset-first",
    "box-shadow",
    "box-shadow:inset 0 -2px blue",
    [[0, -2, 0, 0, 0xff0000ff, 1]]
  ],
  [
    "inset-last",
    "box-shadow",
    "box-shadow:red 1px 2px 3px 4px inset",
    [[1, 2, 3, 4, red, 1]]
  ],
  [
    "inset-mixed",
    "box-shadow",
    "box-shadow:0 1px red,inset 0 2px red",
    [
      [0, 1, 0, 0, red],
      [0, 2, 0, 0, red, 1]
    ]
  ],
  [
    "inset-twice",
    "box-shadow",
    base + "box-shadow:inset 0 1px inset",
    [[2, 3, 4, 1, red]]
  ],
  ["split-lengths", "box-shadow", base + "box-shadow:1px red 2px", [[2, 3, 4, 1, red]]],
  [
    "position-inset",
    "box-shadow-position",
    base + "box-shadow-position:inset",
    [[2, 3, 4, 1, red, 1]]
  ],
  [
    "position-outset",
    "box-shadow-position",
    "box-shadow:inset 1px 2px red;box-shadow-position:outset",
    [[1, 2, 0, 0, red]]
  ],
  [
    "position-list",
    "box-shadow-position",
    "box-shadow-offset:1px 2px,3px 4px;box-shadow-color:red;box-shadow-position:outset,inset",
    [
      [1, 2, 0, 0, red],
      [3, 4, 0, 0, red, 1]
    ]
  ]
] as [string, string, string, number[][]][]) {
  cases.push([
    "shadow-" + name,
    "properties/" + property,
    css,
    { shadow_layers: expected }
  ]);
}
for (const [line, want] of [
  ["underline", 1],
  ["line-through", 2],
  ["underline line-through", 3],
  ["none", 0]
] as const) {
  cases.push([
    "decoration-line-" + want,
    "properties/text-decoration-line",
    "text-decoration-color:red;text-decoration-line:" + line,
    { decoration: want, decoration_color: 0xff0000 }
  ]);
}
cases.push([
  "decoration-line-rollback",
  "properties/text-decoration-line",
  "text-decoration-line:underline;text-decoration-line:none underline",
  { decoration: 1 }
]);
cases.push([
  "decoration-color-black",
  "properties/text-decoration-color",
  "color:red;text-decoration-line:underline;text-decoration-color:black",
  { decoration: 1, decoration_color: 0, decoration_color_set: 1 }
]);
cases.push([
  "decoration-color-current",
  "properties/text-decoration-color",
  "text-decoration-color:red;text-decoration-color:currentcolor",
  { decoration_color: 0, decoration_color_set: 0 }
]);
cases.push([
  "decoration-color-rollback",
  "properties/text-decoration-color",
  "text-decoration-color:red;text-decoration-color:mystery",
  { decoration_color: 0xff0000 }
]);
cases.push([
  "decoration-color-inherit",
  "properties/text-decoration-color",
  "main{color:red;text-decoration-color:currentcolor}#target{color:blue;text-decoration-color:inherit}",
  { decoration_color: 0xff0000, decoration_color_set: 1 },
  "sheet"
]);
cases.push([
  "decoration-line-inherit",
  "properties/text-decoration-line",
  "main{text-decoration-line:line-through}#target{text-decoration-line:inherit}",
  { decoration: 2 },
  "sheet"
]);
cases.push([
  "decoration-line-reset",
  "properties/text-decoration-line",
  "text-decoration-line:underline;text-decoration-line:initial",
  { decoration: 0 }
]);
cases.push([
  "decoration-shorthand-reset",
  "properties/text-decoration",
  "text-decoration:underline red;text-decoration:line-through",
  { decoration: 2, decoration_color: 0, decoration_color_set: 0 }
]);
