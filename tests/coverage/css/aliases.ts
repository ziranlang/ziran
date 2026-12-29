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

// WHATWG Compat §3.1 and §3.4.1. Test the cascade through resolved keyframes,
// timing at half progress and the transition flag used by the UI host.
const pulse =
  "@keyframes pulse{from{width:12px;opacity:.25}to{width:44px;opacity:.75}}";
const resolved = {
  keyframes: [
    [0, 0.25, 12],
    [1, 0.75, 44]
  ]
};

function motion(
  property: string,
  value: string,
  expected: Record<string, unknown>,
  setup = ""
) {
  for (const prefix of ["-webkit-", ""]) {
    const name = prefix + property;
    aliasCases.push([
      `motion-alias-${name}`,
      `properties/${name}`,
      `${pulse}#target{${setup}${name}:${value}}`,
      expected,
      "sheet"
    ]);
  }
}

motion("animation", "pulse 1.25s linear -250ms 3 alternate both paused", {
  ...resolved,
  duration_ms: 1250,
  delay_ms: -250,
  iterations: 3,
  animation_direction: 2,
  fill_mode: 3,
  paused: 1,
  animation_midpoint: 0.5
});
motion("animation-name", "pulse", resolved);
const animation = "animation:pulse 1s;";
motion("animation-delay", "-125ms", { delay_ms: -125 }, animation);
motion(
  "animation-direction",
  "alternate-reverse",
  { animation_direction: 3 },
  animation
);
motion("animation-duration", "2.5s", { duration_ms: 2500 }, animation);
motion("animation-fill-mode", "forwards", { fill_mode: 2 }, animation);
motion("animation-iteration-count", "2.5", { iterations: 2.5 }, animation);
motion("animation-play-state", "paused", { paused: 1 }, animation);
motion(
  "animation-timing-function",
  "steps(4,jump-both)",
  { animation_midpoint: 0.6 },
  animation
);
motion("transition", "width 2s linear -100ms", {
  transition_rules: 1,
  width_duration_ms: 2000,
  width_delay_ms: -100,
  width_midpoint: 0.5
});
motion("transition-duration", "350ms", { transition_rules: 1, width_duration_ms: 350 });
motion("transition-delay", "125ms", { transition_rules: 1, width_delay_ms: 125 });
motion(
  "transition-property",
  "width",
  { width_duration_ms: 700 },
  "transition:height .7s;"
);
motion(
  "transition-timing-function",
  "steps(4,start)",
  { width_midpoint: 0.75 },
  "transition:width 1s;"
);
aliasCases.push(
  [
    "legacy-keyframes",
    "atrules/@-webkit-keyframes",
    pulse.replace("@keyframes", "@-webkit-keyframes") + "#target{animation:pulse 1s}",
    resolved,
    "sheet"
  ],
  [
    "legacy-duration-invalid",
    "properties/-webkit-animation-duration",
    "#target{animation:pulse 1s;-webkit-animation-duration:2s;-webkit-animation-duration:-1s}",
    { duration_ms: 2000 },
    "sheet"
  ],
  [
    "legacy-background-clip",
    "properties/-webkit-background-clip",
    "padding:9px;-webkit-background-clip:content-box",
    { bg_clip: [9, 9, 9, 9] }
  ],
  [
    "legacy-background-origin",
    "properties/-webkit-background-origin",
    "padding:9px;-webkit-background-origin:content-box",
    { bg_origin: [9, 9], bg_area: [82, 62] }
  ],
  [
    "legacy-background-size",
    "properties/-webkit-background-size",
    "-webkit-background-size:50% 25%",
    { bg_size: [50, 20] }
  ]
);

// CSS Transforms 1 §§4–5, 9. Percentages stay relative to the reference box.
alias("box-sizing", "border-box", { box_sizing: 1 });
alias("transform", "scale(2,3) translate(25%,4px)", {
  transform_set: 1,
  matrix: [2, 0, 0, 3, 0, 12],
  translation_percent: [50, 0, 0, 0]
});
alias("transform-origin", "center 10px", { origin: [0, 50, 1, 10] });
for (const prefix of ["", "-webkit-"]) {
  const t = prefix + "transform",
    o = t + "-origin";
  for (const [id, value] of [
    ["unitless", "translate(7)"],
    ["trailing", "none scale(2)"],
    ["wrong-angle", "rotate(2)"],
    ["wrong-length", "translateY(3deg)"]
  ]) {
    aliasCases.push([
      `geometry-${t}-${id}`,
      `properties/${t}`,
      `transform:translateX(5px);${t}:${value}`,
      { transform_set: 1, matrix: [1, 0, 0, 1, 5, 0] }
    ]);
  }
  for (const [id, value] of [
    ["wrong-axis", "top 20px"],
    ["unitless", "4 5"],
    ["both-x", "left right"]
  ]) {
    aliasCases.push([
      `geometry-${o}-${id}`,
      `properties/${o}`,
      `transform-origin:right bottom;${o}:${value}`,
      { origin: [2, 100, 2, 100] }
    ]);
  }
  aliasCases.push(
    [
      `geometry-${t}-zero`,
      `properties/${t}`,
      `${t}:rotate(0) skew(0,0) translate(0,7px)`,
      { transform_set: 1, matrix: [1, 0, 0, 1, 0, 7] }
    ],
    [
      `geometry-${o}-reversed`,
      `properties/${o}`,
      `${o}:bottom left`,
      { origin: [2, 0, 2, 100] }
    ],
    [
      `geometry-${t}-inherit`,
      `properties/${t}`,
      `.container{transform:scale(3) translateY(10%)}#target{${t}:inherit}`,
      {
        transform_set: 1,
        matrix: [3, 0, 0, 3, 0, 0],
        translation_percent: [0, 0, 0, 30]
      },
      "sheet"
    ],
    [
      `geometry-${o}-inherit`,
      `properties/${o}`,
      `.container{transform-origin:10px 80%}#target{${o}:inherit}`,
      { origin: [1, 10, 2, 80] },
      "sheet"
    ]
  );
}
