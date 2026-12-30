type Case = readonly [string, string, string, Record<string, unknown>];
export const cases: Case[] = [];
const sides = ["top", "right", "bottom", "left"];
for (const [i, side] of sides.entries()) {
  const edges = [0, 0, 0, 0];
  edges[i] = 7;
  cases.push([
    "box-border-" + side,
    "properties/border-" + side,
    `border-${side}:7px solid #123456`,
    { edge_width: edges }
  ]);
  cases.push([
    "box-border-" + side + "-width",
    "properties/border-" + side + "-width",
    `border-${side}-width:7px`,
    { edge_width: edges }
  ]);
  const colors = [0, 0, 0, 0];
  colors[i] = 0x123456;
  cases.push([
    "box-border-" + side + "-color",
    "properties/border-" + side + "-color",
    `border-${side}-color:#123456`,
    { edge_color: colors }
  ]);
  for (const kind of ["margin", "padding"]) {
    const values = [0, 0, 0, 0];
    values[i] = 7;
    cases.push([
      `box-${kind}-${side}`,
      `properties/${kind}-${side}`,
      `${kind}-${side}:7px`,
      { [kind]: values }
    ]);
  }
}
cases.push(
  ["box-appearance", "properties/appearance", "appearance:auto", { appearance: 1 }],
  [
    "box-appearance-clear",
    "properties/appearance",
    "appearance:auto;appearance:none",
    { appearance: 0 }
  ],
  [
    "box-pointer-events",
    "properties/pointer-events",
    "pointer-events:none",
    { pointer_events: 1 }
  ],
  [
    "box-opacity",
    "properties/opacity",
    "opacity:25%",
    { opacity: 0.25, opacity_set: 1 }
  ],
  [
    "box-opacity-value",
    "types/opacity-value for opacity",
    "opacity:.75",
    { opacity: 0.75, opacity_set: 1 }
  ],
  [
    "box-opacity-clamp",
    "properties/opacity",
    "opacity:250%",
    { opacity: 1, opacity_set: 1 }
  ],
  [
    "box-opacity-invalid-rollback",
    "properties/opacity",
    "opacity:.5;opacity:invalid",
    { opacity: 0.5, opacity_set: 1 }
  ],
  [
    "box-flex-basis",
    "properties/flex-basis",
    "flex-basis:37px",
    { basis: 37, basis_mode: 1 }
  ],
  [
    "box-flex-shorthand",
    "properties/flex",
    "flex:2 3 37px",
    { grow: 2, shrink: 3, basis: 37, basis_mode: 1 }
  ],
  ["box-column-gap", "properties/column-gap", "column-gap:7px", { column_gap: 7 }],
  [
    "box-line-clamp",
    "properties/line-clamp",
    "line-clamp:3",
    { line_clamp: 3, clamp_kind: 0 }
  ],
  [
    "box-line-clamp-bare",
    "properties/line-clamp",
    "line-clamp:2 no-ellipsis",
    { line_clamp: 2, clamp_kind: 1 }
  ],
  [
    "box-line-clamp-rollback",
    "properties/line-clamp",
    "line-clamp:3;line-clamp:0",
    { line_clamp: 3 }
  ],
  [
    "box-line-clamp-none",
    "properties/line-clamp",
    "-webkit-line-clamp:3;line-clamp:none",
    { line_clamp: 0, clamp_kind: 0 }
  ],
  [
    "box-webkit-line-clamp-rollback",
    "properties/-webkit-line-clamp",
    "-webkit-line-clamp:3;-webkit-line-clamp:2 no-ellipsis;-webkit-box-orient:vertical;-webkit-box-orient:none",
    { line_clamp: 3, clamp_kind: 2, old_vertical: 1 }
  ],
  [
    "box-webkit-line-clamp",
    "properties/-webkit-line-clamp",
    "display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:3",
    { display: 1, line_clamp: 3, clamp_kind: 2, old_box: 1, old_vertical: 1 }
  ],
  [
    "box-webkit-line-clamp-display",
    "properties/-webkit-line-clamp",
    "display:-webkit-box;-webkit-line-clamp:3;display:block",
    { line_clamp: 3, old_box: 0 }
  ],
  [
    "box-text-overflow",
    "properties/text-overflow",
    "text-overflow:ellipsis",
    { text_overflow: 1 }
  ],
  [
    "box-text-overflow-reset",
    "properties/text-overflow",
    "text-overflow:ellipsis;text-overflow:clip",
    { text_overflow: 0 }
  ],
  [
    "box-edge-width-reset",
    "properties/border-left-width",
    "border-left-width:7px;border-left-width:initial",
    { edge_width: [0, 0, 0, 0] }
  ],
  [
    "box-edge-invalid-rollback",
    "properties/border-right",
    "border-right:7px solid red;border-right:-1px solid blue",
    { edge_width: [0, 7, 0, 0], edge_color: [0, 0xff0000, 0, 0] }
  ]
);
