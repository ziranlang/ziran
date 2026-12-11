// Computed logical properties use the final cascaded writing mode and direction.
// These cases do not claim vertical glyph shaping or bidirectional text layout.
type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?,
  string?
];
const prop = (name: string, value: string, expected: Record<string, unknown>): Case => [
  "logical-" + name,
  "properties/" + name,
  name + ":" + value,
  expected
];
export const cases: Case[] = [
  prop("writing-mode", "vertical-rl", { writing_mode: 1 }),
  prop("direction", "rtl", { text_direction: 1 })
];
cases.push(prop("inline-size", "37px", { width: 37 }));
cases.push(prop("block-size", "37px", { height: 37 }));
cases.push(prop("min-inline-size", "37px", { min_width: 37 }));
cases.push(prop("min-block-size", "37px", { min_height: 37 }));
cases.push(prop("max-inline-size", "37px", { max_width: 37 }));
cases.push(prop("max-block-size", "37px", { max_height: 37 }));
cases.push(prop("overflow-inline", "hidden", { overflow_x: 3 }));
cases.push(prop("overflow-block", "hidden", { overflow_y: 3 }));
cases.push(prop("margin-inline", "3px 7px", { margin: [0, 7, 0, 3] }));
cases.push(prop("margin-inline-start", "9px", { margin: [0, 0, 0, 9] }));
cases.push(prop("margin-inline-end", "9px", { margin: [0, 9, 0, 0] }));
cases.push(prop("margin-block", "3px 7px", { margin: [3, 0, 7, 0] }));
cases.push(prop("margin-block-start", "9px", { margin: [9, 0, 0, 0] }));
cases.push(prop("margin-block-end", "9px", { margin: [0, 0, 9, 0] }));
cases.push(prop("padding-inline", "3px 7px", { padding: [0, 7, 0, 3] }));
cases.push(prop("padding-inline-start", "9px", { padding: [0, 0, 0, 9] }));
cases.push(prop("padding-inline-end", "9px", { padding: [0, 9, 0, 0] }));
cases.push(prop("padding-block", "3px 7px", { padding: [3, 0, 7, 0] }));
cases.push(prop("padding-block-start", "9px", { padding: [9, 0, 0, 0] }));
cases.push(prop("padding-block-end", "9px", { padding: [0, 0, 9, 0] }));
cases.push(prop("border-inline", "3px solid #123456", { edge_width: [0, 3, 0, 3] }));
cases.push(
  prop("border-inline-start", "3px solid #123456", { edge_width: [0, 0, 0, 3] })
);
cases.push(
  prop("border-inline-end", "3px solid #123456", { edge_width: [0, 3, 0, 0] })
);
cases.push(prop("border-block", "3px solid #123456", { edge_width: [3, 0, 3, 0] }));
cases.push(
  prop("border-block-start", "3px solid #123456", { edge_width: [3, 0, 0, 0] })
);
cases.push(prop("border-block-end", "3px solid #123456", { edge_width: [0, 0, 3, 0] }));
cases.push(prop("border-inline-width", "3px", { edge_width: [0, 3, 0, 3] }));
cases.push(prop("border-inline-start-width", "3px", { edge_width: [0, 0, 0, 3] }));
cases.push(prop("border-inline-end-width", "3px", { edge_width: [0, 3, 0, 0] }));
cases.push(prop("border-block-width", "3px", { edge_width: [3, 0, 3, 0] }));
cases.push(prop("border-block-start-width", "3px", { edge_width: [3, 0, 0, 0] }));
cases.push(prop("border-block-end-width", "3px", { edge_width: [0, 0, 3, 0] }));
cases.push(
  prop("border-inline-color", "#123456", { edge_color: [0, 1193046, 0, 1193046] })
);
cases.push(
  prop("border-inline-start-color", "#123456", { edge_color: [0, 0, 0, 1193046] })
);
cases.push(
  prop("border-inline-end-color", "#123456", { edge_color: [0, 1193046, 0, 0] })
);
cases.push(
  prop("border-block-color", "#123456", { edge_color: [1193046, 0, 1193046, 0] })
);
cases.push(
  prop("border-block-start-color", "#123456", { edge_color: [1193046, 0, 0, 0] })
);
cases.push(
  prop("border-block-end-color", "#123456", { edge_color: [0, 0, 1193046, 0] })
);
cases.push([
  "logical-axes-horizontal-tb-ltr",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:horizontal-tb;direction:ltr",
  { margin: [11, 7, 13, 3] }
]);
cases.push([
  "logical-axes-horizontal-tb-rtl",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:horizontal-tb;direction:rtl",
  { margin: [11, 3, 13, 7] }
]);
cases.push([
  "logical-axes-vertical-rl-ltr",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:vertical-rl;direction:ltr",
  { margin: [3, 11, 7, 13] }
]);
cases.push([
  "logical-axes-vertical-rl-rtl",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:vertical-rl;direction:rtl",
  { margin: [7, 11, 3, 13] }
]);
cases.push([
  "logical-axes-vertical-lr-ltr",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:vertical-lr;direction:ltr",
  { margin: [3, 13, 7, 11] }
]);
cases.push([
  "logical-axes-vertical-lr-rtl",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:vertical-lr;direction:rtl",
  { margin: [7, 13, 3, 11] }
]);
cases.push([
  "logical-axes-sideways-rl-ltr",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:sideways-rl;direction:ltr",
  { margin: [3, 11, 7, 13] }
]);
cases.push([
  "logical-axes-sideways-rl-rtl",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:sideways-rl;direction:rtl",
  { margin: [7, 11, 3, 13] }
]);
cases.push([
  "logical-axes-sideways-lr-ltr",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:sideways-lr;direction:ltr",
  { margin: [7, 13, 3, 11] }
]);
cases.push([
  "logical-axes-sideways-lr-rtl",
  "properties/margin-inline",
  "margin-inline:3px 7px;margin-block:11px 13px;writing-mode:sideways-lr;direction:rtl",
  { margin: [3, 13, 7, 11] }
]);
cases.push(
  [
    "logical-vertical-size",
    "properties/inline-size",
    "inline-size:37px;block-size:53px;writing-mode:vertical-rl",
    { width: 53, height: 37 }
  ],
  [
    "logical-cascade-axes",
    "properties/direction",
    ".card{margin-inline-start:7px;direction:ltr}#target{direction:rtl}",
    { margin: [0, 7, 0, 0], text_direction: 1 },
    "sheet"
  ],
  [
    "logical-important-axes",
    "properties/writing-mode",
    "#target{writing-mode:vertical-rl!important}.card{margin-inline-start:7px;writing-mode:horizontal-tb}",
    { margin: [7, 0, 0, 0], writing_mode: 1 },
    "sheet"
  ],
  [
    "logical-inline-axes",
    "properties/writing-mode",
    ".card{margin-block-start:7px}",
    { margin: [0, 7, 0, 0] },
    "sheet",
    "writing-mode:vertical-rl"
  ],
  [
    "logical-order-before",
    "properties/margin-inline-start",
    "margin-left:3px;margin-inline-start:7px",
    { margin: [0, 0, 0, 7] }
  ],
  [
    "logical-order-after",
    "properties/margin-inline-start",
    "margin-inline-start:7px;margin-left:3px",
    { margin: [0, 0, 0, 3] }
  ],
  [
    "logical-invalid-pair-atomic",
    "properties/padding-inline",
    "padding-inline:3px 7px;padding-inline:9px -2px",
    { padding: [0, 7, 0, 3] }
  ],

  [
    "logical-too-many-values",
    "properties/margin-inline",
    "margin-inline:3px 7px;margin-inline:1px 2px 3px",
    { margin: [0, 7, 0, 3] }
  ],
  [
    "logical-css-wide-pair",
    "properties/margin-inline",
    "margin-inline:3px 7px;margin-inline:inherit 2px",
    { margin: [0, 7, 0, 3] }
  ],
  [
    "logical-parent-axes",
    "properties/margin-inline-start",
    "main{margin-inline-start:11px;writing-mode:vertical-rl}.card{writing-mode:horizontal-tb;margin-inline-start:inherit}",
    { margin: [0, 0, 0, 11], writing_mode: 0 },
    "sheet"
  ],
  [
    "logical-parent-size",
    "properties/inline-size",
    "main{writing-mode:vertical-rl;inline-size:37px}.card{writing-mode:horizontal-tb;inline-size:inherit}",
    { width: 37, width_mode: 1 },
    "sheet"
  ],
  [
    "logical-inherited-axes",
    "properties/writing-mode",
    "main{writing-mode:vertical-lr;direction:rtl}.card{padding-inline-start:9px}",
    { padding: [0, 0, 9, 0], writing_mode: 2, text_direction: 1 },
    "sheet"
  ],
  [
    "logical-variable-axes",
    "properties/direction",
    "--flow:rtl;margin-inline-start:9px;direction:var(--flow)",
    { margin: [0, 9, 0, 0] }
  ],
  [
    "logical-invalid-writing",
    "properties/writing-mode",
    "writing-mode:vertical-rl;writing-mode:nonsense;inline-size:37px",
    { height: 37, writing_mode: 1 }
  ],
  [
    "logical-unset-writing",
    "properties/writing-mode",
    "main{writing-mode:vertical-lr}.card{writing-mode:unset;inline-size:37px}",
    { height: 37, writing_mode: 2 },
    "sheet"
  ]
);

cases.push([
  "logical-inherit-absolute-cross-axis",
  "properties/min-inline-size",
  "main{writing-mode:vertical-rl;min-width:50%;min-height:37px}.card{writing-mode:horizontal-tb;min-inline-size:inherit}",
  { min_width: 37 },
  "sheet"
]);
cases.push([
  "logical-inherit-percentage-height-unsupported",
  "properties/min-inline-size",
  "main{min-inline-size:50%}.card{writing-mode:vertical-rl;min-inline-size:10px;min-inline-size:inherit}",
  { min_height: 10 },
  "sheet"
]);
