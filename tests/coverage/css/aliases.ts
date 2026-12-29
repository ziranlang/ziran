// Legacy name mappings from https://compat.spec.whatwg.org/#css-prefixed-aliases
// and https://drafts.csswg.org/css-gaps-1/#gap-legacy. Expected fields are
// explicit, so an ignored canonical property cannot make both controls pass.
type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?
];
export const aliasCases: Case[] = [];

function alias(
  name: string,
  value: string,
  expected: Record<string, unknown>,
  prefix = "-webkit-"
) {
  const legacy = prefix + name;
  aliasCases.push(
    [`legacy-${legacy}`, `properties/${legacy}`, `${legacy}:${value}`, expected],
    [`canonical-${legacy}`, `properties/${name}`, `${name}:${value}`, expected],
    [
      `supports-${legacy}`,
      `properties/${legacy}`,
      `#target{width:1px}@supports (${legacy}:${value}){#target{width:41px}}@supports (${legacy}:garbage){#target{width:99px}}`,
      { width: 41 },
      "sheet"
    ]
  );
}

alias("align-content", "space-between", { align_content: 4 });
alias("align-items", "center", { align: 1 });
alias("align-self", "center", { align_self: 1 });
alias("justify-content", "space-evenly", { justify: 5 });
alias("order", "-7", { order: -7 });
alias("flex", "2 3 37px", { grow: 2, shrink: 3, basis: 37, basis_mode: 1 });
alias("flex-basis", "37px", { basis: 37, basis_mode: 1 });
alias("flex-grow", "2.5", { grow: 2.5 });
alias("flex-shrink", "0.5", { shrink: 0.5 });
alias("flex-direction", "column-reverse", { direction: 3 });
alias("flex-wrap", "wrap-reverse", { wrap: 2 });
alias("flex-flow", "wrap column", { direction: 1, wrap: 1 });
alias("gap", "7px 11px", { row_gap: 7, column_gap: 11 }, "grid-");
alias("row-gap", "13px", { row_gap: 13 }, "grid-");
alias("column-gap", "17px", { column_gap: 17 }, "grid-");
alias("box-shadow", "0px 2px 4px #12345680", { shadows: 1, shadow_color: 0x80123456 });
alias("border-radius", "3px 5px 7px 9px", { border_radii: [3, 3, 5, 5, 7, 7, 9, 9] });
for (const [i, corner] of [
  "top-left",
  "top-right",
  "bottom-right",
  "bottom-left"
].entries()) {
  const radii = Array(8).fill(0);
  radii.splice(i * 2, 2, 9, 15);
  alias(`border-${corner}-radius`, "9px 15px", { border_radii: radii });
}
aliasCases.push(
  [
    "legacy-important",
    "properties/-webkit-order",
    "-WEBKIT-ORDER:9!important;order:4",
    { order: 9 }
  ],
  [
    "legacy-shorthand",
    "properties/grid-gap",
    "gap:1px;grid-gap:2px 3px;row-gap:5px",
    { row_gap: 5, column_gap: 3 }
  ],
  [
    "legacy-variable",
    "properties/-webkit-flex",
    "--factor:4;-webkit-flex:var(--factor) 2 7px;flex-grow:3",
    { grow: 3, shrink: 2, basis: 7 }
  ],
  [
    "legacy-unknown",
    "properties/-webkit-order",
    "order:3;-webkit-width:55px;-webkit-order:garbage",
    { order: 3, width: 0 }
  ]
);
