// Legacy name mappings from https://compat.spec.whatwg.org/#css-prefixed-aliases
// and https://drafts.csswg.org/css-gaps-1/#gap-legacy. Expected fields are
// explicit, so an ignored canonical property cannot make both controls pass.
type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet" | "placeholder")?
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

// WHATWG Compat §§3.4.4–5 and the 2009 W3C Flexbox draft's keyword tables.
// The mapped fields are the inputs to native flex layout.
for (const [suffix, valid, invalid, expected] of [
  ["align", "center", "flex-start", { align: 1 }],
  ["align", "end", "justify", { align: 2 }],
  ["align", "stretch", "space-around", { align: 3 }],
  ["pack", "justify", "space-between", { justify: 3 }],
  ["pack", "end", "stretch", { justify: 2 }],
  ["pack", "center", "flex-end", { justify: 1 }],
  ["orient", "vertical", "none", { direction: 1, old_vertical: 1 }],
  ["orient", "block-axis", "column", { direction: 1, old_vertical: 1 }],
  ["flex", "2.5", "-1", { grow: 2.5 }],
  ["ordinal-group", "7", "0", { order: 7 }],
  ["ordinal-group", "3", "1.5", { order: 3 }]
] as const) {
  const name = `-webkit-box-${suffix}`;
  const id = `legacy-box-${suffix}-${valid}`;
  aliasCases.push(
    [id, `properties/${name}`, `${name}:${valid};${name}:${invalid}`, expected],
    [
      `${id}-supports`,
      `properties/${name}`,
      `#target{width:1px}@supports (${name}:${valid}){#target{width:41px}}@supports (${name}:${invalid}){#target{width:99px}}`,
      { width: 41 },
      "sheet"
    ]
  );
}
for (const display of ["box", "inline-box", "flex", "inline-flex"]) {
  aliasCases.push([
    `legacy-display-${display}`,
    "properties/display",
    `display:-webkit-${display}`,
    { display: 2, old_box: +display.endsWith("box") }
  ]);
}
aliasCases.push(
  [
    "legacy-box-axis-reset",
    "properties/-webkit-box-orient",
    "flex-direction:column;-webkit-box-orient:inline-axis",
    { direction: 0, old_vertical: 0 }
  ],
  [
    "legacy-box-align-start",
    "properties/-webkit-box-align",
    "align-items:center;-webkit-box-align:start",
    { align: 0 }
  ],
  [
    "legacy-box-pack-start",
    "properties/-webkit-box-pack",
    "justify-content:center;-webkit-box-pack:start",
    { justify: 0 }
  ],
  [
    "legacy-box-variable",
    "properties/-webkit-box-pack",
    "--packing:justify;-webkit-box-pack:var(--packing)",
    { justify: 3 }
  ],
  [
    "legacy-box-important",
    "properties/-webkit-box-flex",
    "-WEBKIT-BOX-FLEX:4!important;flex-grow:2",
    { grow: 4 }
  ],
  [
    "legacy-box-source-order",
    "properties/-webkit-box-flex",
    "-webkit-box-flex:4;flex-grow:2",
    { grow: 2 }
  ],
  [
    "legacy-box-reset",
    "properties/-webkit-box-flex",
    "flex-grow:4;flex-shrink:3;-webkit-box-flex:initial",
    { grow: 0, shrink: 3 }
  ],
  [
    "legacy-box-inherit",
    "properties/-webkit-box-ordinal-group",
    ".container{order:5;align-items:end;justify-content:center;flex-grow:2;-webkit-box-orient:vertical}#target{-webkit-box-ordinal-group:inherit;-webkit-box-align:inherit;-webkit-box-pack:inherit;-webkit-box-flex:inherit;-webkit-box-orient:inherit}",
    { order: 5, align: 2, justify: 1, grow: 2, direction: 1, old_vertical: 1 },
    "sheet"
  ]
);

// CSS UI 4 §§6.1 and 7.1, CSS Text 3 §5.4 and WHATWG Compat §3.6.1.
const hint = "selectors/::-webkit-input-placeholder";
const select = "properties/-webkit-user-select";
const appearance = "properties/-webkit-appearance";
const wrap = "properties/word-wrap";
for (const [keyword, value] of [
  ["none", 0],
  ["text", 1],
  ["all", 2],
  ["contain", 3]
] as const) {
  aliasCases.push([
    `field-select-${keyword}`,
    select,
    `user-select:text;-webkit-user-select:${keyword};-webkit-user-select:garbage`,
    { user_select: value }
  ]);
}
for (const [keyword, value] of [
  ["normal", 0],
  ["break-word", 1],
  ["anywhere", 2]
] as const) {
  aliasCases.push([
    `field-wrap-${keyword}`,
    wrap,
    `overflow-wrap:break-word;word-wrap:${keyword};word-wrap:invalid`,
    { overflow_wrap: value }
  ]);
}
aliasCases.push(
  [
    "field-select-inherit",
    select,
    ".container{user-select:all}.card{user-select:none;-webkit-user-select:inherit}",
    { user_select: 2 },
    "sheet"
  ],
  [
    "field-select-auto",
    select,
    ".container{user-select:all}.card{user-select:text;-webkit-user-select:auto}",
    { user_select: 2 },
    "sheet"
  ],
  [
    "field-select-important",
    select,
    "-webkit-user-select:all!important;user-select:none",
    { user_select: 2 }
  ],
  [
    "field-select-invalid",
    select,
    "user-select:all;user-select:invalid",
    { user_select: 2 }
  ],
  ["field-appearance-auto", appearance, "-WEBKIT-APPEARANCE:AUTO", { appearance: 1 }],
  [
    "field-appearance-none",
    appearance,
    "appearance:auto;-webkit-appearance:none",
    { appearance: 0 }
  ],
  [
    "field-appearance-inherit",
    appearance,
    ".container{appearance:auto}.card{-webkit-appearance:inherit}",
    { appearance: 1 },
    "sheet"
  ],
  [
    "field-appearance-reset",
    appearance,
    "appearance:auto;-webkit-appearance:initial",
    { appearance: 0 }
  ],
  [
    "field-wrap-inherit",
    wrap,
    ".container{word-wrap:anywhere}.card{overflow-wrap:normal;word-wrap:unset}",
    { overflow_wrap: 2 },
    "sheet"
  ],
  [
    "field-wrap-order",
    wrap,
    "word-wrap:anywhere;overflow-wrap:break-word",
    { overflow_wrap: 1 }
  ],
  [
    "field-hint-color",
    hint,
    "input{color:#123456}input::-webkit-input-placeholder{color:#abcdef}",
    { color: 0xabcdef },
    "placeholder"
  ],
  [
    "field-hint-case",
    hint,
    ".card::-WEBKIT-INPUT-PLACEHOLDER{color:#334455}",
    { color: 0x334455 },
    "placeholder"
  ],
  [
    "field-hint-order",
    hint,
    "input::placeholder{color:red}input::-webkit-input-placeholder{color:blue}",
    { color: 255 },
    "placeholder"
  ],
  [
    "field-hint-specificity",
    hint,
    "#target::placeholder{color:red}.card::-webkit-input-placeholder{color:blue}",
    { color: 0xff0000 },
    "placeholder"
  ],
  [
    "field-hint-origin",
    hint,
    "#target{color:red}#target::-webkit-input-placeholder{color:blue}",
    { color: 0xff0000 },
    "sheet"
  ],
  [
    "field-hint-scope",
    hint,
    "textarea::-webkit-input-placeholder{color:red}input{color:#234567}",
    { color: 0x234567 },
    "placeholder"
  ],
  [
    "field-hint-supports",
    hint,
    "@supports selector(input::-webkit-input-placeholder){#target{width:43px}}@supports selector(input::-webkit-input-placeholder(x)){#target{width:99px}}",
    { width: 43 },
    "sheet"
  ]
);
for (const [name, value] of [
  ["-webkit-user-select", "all"],
  ["-webkit-appearance", "none"],
  ["word-wrap", "anywhere"],
  ["user-select", "text"]
]) {
  aliasCases.push([
    `field-supports-${name}`,
    `properties/${name}`,
    `@supports (${name}:${value}){#target{width:43px}}@supports (${name}:garbage){#target{width:99px}}`,
    { width: 43 },
    "sheet"
  ]);
}
aliasCases.push(
  [
    "field-select-initial",
    select,
    ".container{user-select:all}.card{user-select:text;-webkit-user-select:initial}",
    { user_select: 2 },
    "sheet"
  ],
  [
    "field-wrap-query",
    wrap,
    ".container{word-wrap:anywhere}@container style(overflow-wrap:anywhere){#target{width:37px}}",
    { width: 37 },
    "sheet"
  ],
  [
    "field-wrap-query-reverse",
    wrap,
    ".container{overflow-wrap:break-word}@container style(word-wrap:break-word){#target{width:37px}}",
    { width: 37 },
    "sheet"
  ]
);

// WHATWG Compat §3.4.1 mappings and Webref 8.8.2 property grammars.
// Check the cascade in both directions as well as feature detection. These
// query the substituted declaration tokens, not rasterized masks or 3D scenes.
function legacyQuery(name: string, canonical: string, valid: string, invalid: string) {
  const feature = `properties/${name}`;
  aliasCases.push([
    `compat-support-${name}`,
    feature,
    `#target{width:3px}@supports (${name}:${valid}){#target{width:37px}}@supports (${name}:${invalid}){#target{width:91px}}`,
    { width: 37 },
    "sheet"
  ]);
  for (const [source, target] of [
    [name, canonical],
    [canonical, name]
  ]) {
    aliasCases.push([
      `compat-cascade-${source}-to-${target}`,
      feature,
      `.container{--sample:${valid};${source}:var(--sample);${target}:${invalid}}@container style(${target}:${valid}){#target{width:53px}}`,
      { width: 53 },
      "sheet"
    ]);
  }
}

for (const [name, valid, invalid] of [
  ["backface-visibility", "hidden", "collapse"],
  ["transform-style", "preserve-3d", "preserve-2d"],
  ["perspective", "320px", "-1px"],
  ["perspective-origin", "left top", "left right"],
  ["filter", "blur(2px) contrast(125%)", "blur(3deg)"],
  ["mask", "url(a.png) center / cover no-repeat", "url(a.png) / cover"],
  ["mask-clip", "content-box, no-clip", "padding-box, none"],
  ["mask-composite", "subtract, intersect", "subtract, duplicate"],
  ["mask-image", "none, url(a.png)", "none, 4px"],
  ["mask-origin", "padding-box", "no-clip"],
  ["mask-position", "20% 30%", "20% 30% 40%"],
  ["mask-repeat", "repeat-x, no-repeat", "repeat-x repeat-y"],
  ["mask-size", "12px auto, cover", "cover auto"],
  ["mask-box-image", "url(a.png) 20 fill round", "url(a.png) -1"],
  ["mask-box-image-outset", "2px 3 1px 0", "-2px"],
  ["mask-box-image-repeat", "round stretch", "round repeat stretch"],
  ["mask-box-image-slice", "10% 20 fill", "2px"],
  ["mask-box-image-source", "url(mask.svg)", "2px"],
  ["mask-box-image-width", "auto 3px 10%", "-1px"]
]) {
  legacyQuery(
    `-webkit-${name}`,
    name.replace("mask-box-image", "mask-border"),
    valid,
    invalid
  );
}
for (const [key, good, bad] of [
  ["resolution", "url(a.png) 1x, url(b.png) 2x", "url(a.png) 3px"],
  ["type", '"a.png" type("image/png") 2x', '"a.png" 1x 2x']
]) {
  aliasCases.push([
    `compat-image-set-${key}`,
    "functions/-webkit-image-set()",
    `@supports (background-image:-webkit-image-set(${good})){#target{width:37px}}@supports (background-image:-webkit-image-set(${bad})){#target{width:91px}}`,
    { width: 37 },
    "sheet"
  ]);
}

// CSS Break 3 §3.4 restricts the legacy grammar and maps always to page.
for (const edge of ["before", "after", "inside"]) {
  const name = `page-break-${edge}`;
  const target = `break-${edge}`;
  const legacy = edge === "inside" ? "avoid" : "always";
  const mapped = edge === "inside" ? "avoid" : "page";
  const invalid = edge === "inside" ? "always" : "column";
  aliasCases.push(
    [
      `other-${name}`,
      `properties/${name}`,
      `@supports (${name}:${legacy}){#target{width:37px}}@supports (${name}:${invalid}){#target{width:91px}}`,
      { width: 37 },
      "sheet"
    ],
    [
      `other-map-${name}`,
      `properties/${name}`,
      `.container{--b:${legacy};${name}:var(--b);${name}:${invalid}}@container style(${target}:${mapped}){#target{width:42px}}`,
      { width: 42 },
      "sheet"
    ],
    [
      `other-reverse-${name}`,
      `properties/${name}`,
      `.container{${target}:${mapped}}@container style(${name}:${legacy}){#target{width:42px}}`,
      { width: 42 },
      "sheet"
    ]
  );
}
legacyQuery("font-stretch", "font-width", "87.5%", "-1%");
legacyQuery("-webkit-text-size-adjust", "text-size-adjust", "120%", "12px");
// Webref 8.8.2 touch-action syntax allows one direction per axis and optional pinch zoom.
for (const [key, good, bad] of [
  ["axis", "pan-down pan-left pinch-zoom", "pan-left pan-right"],
  ["zoom", "pinch-zoom pan-y", "pan-y pan-up"],
  ["gesture", "manipulation", "manipulation pinch-zoom"],
  ["none", "none", "none pan-x"],
  ["auto", "auto", "auto pan-y"]
]) {
  aliasCases.push(
    [
      `other-touch-${key}`,
      "properties/touch-action",
      `@supports (touch-action:${good}){#target{width:37px}}@supports (touch-action:${bad}){#target{width:91px}}`,
      { width: 37 },
      "sheet"
    ],
    [
      `other-touch-value-${key}`,
      "properties/touch-action",
      `.container{touch-action:${good};touch-action:${bad}}@container style(touch-action:${good}){#target{width:42px}}`,
      { width: 42 },
      "sheet"
    ]
  );
}

// CSS 2.2 §11.1.2. The leading mask marks rect() and non-auto edges.
for (const [key, value, rect] of [
  ["comma", "rect(1px, 20px, 15px, -5px)", [31, 1, 20, 15, -5]],
  ["spaces", "rect(auto 40px auto 0)", [26, 0, 40, 0, 0]],
  ["all-auto", "rect(auto,auto,auto,auto)", [16, 0, 0, 0, 0]],
  ["reset", "rect(1px,2px,3px,4px);clip:initial", [0, 0, 0, 0, 0]],
  ["bad-count", "rect(0,20px,30px,0);clip:rect(2px,4px,6px)", [31, 0, 20, 30, 0]],
  ["bad-unit", "rect(0,20px,30px,0);clip:rect(2px,4%,6px,0)", [31, 0, 20, 30, 0]]
] as const) {
  aliasCases.push([
    `crop-${key}`,
    "properties/clip",
    `clip:${value}`,
    { clip_rect: rect }
  ]);
}
aliasCases.push([
  "crop-inherited",
  "properties/clip",
  ".container{clip:rect(1px,2px,3px,4px)}#target{clip:inherit}",
  { clip_rect: [31, 1, 2, 3, 4] },
  "sheet"
]);

// https://compat.spec.whatwg.org/#text-fill-and-stroking
for (const [name, good, bad] of [
  ["fill-color", "red", "2px"],
  ["stroke-color", "transparent", "thin"],
  ["stroke-width", "0.5px", "-1px"],
  ["stroke", "blue thick", "red green"]
]) {
  const property = `-webkit-text-${name}`;
  aliasCases.push([
    `ink-supports-${name}`,
    `properties/${property}`,
    `@supports (${property}:${good}){#target{width:37px}}@supports (${property}:${bad}){#target{width:91px}}`,
    { width: 37 },
    "sheet"
  ]);
}
for (const [key, name, value, expected] of [
  ["independent", "fill-color", "red", { text_fill: 0xff0000, color: 0x123456 }],
  ["alpha", "fill-color", "rgb(1 2 3 / 50%)", { text_fill: 0x81010203 }],
  [
    "invalid",
    "fill-color",
    "transparent;-webkit-text-fill-color:bogus",
    { text_fill: 0x1000000 }
  ],
  [
    "current",
    "fill-color",
    "red;-webkit-text-fill-color:currentColor",
    { text_fill: 0x123456 }
  ],
  ["stroke", "stroke-color", "blue", { stroke_color: 255, stroke_width: 0 }],
  ["fraction", "stroke-width", "1.25px", { stroke_width: 1.25 }],
  [
    "negative",
    "stroke-width",
    "thin;-webkit-text-stroke-width:-2px",
    { stroke_width: 1 }
  ],
  ["units", "stroke-width", "medium;-webkit-text-stroke-width:4", { stroke_width: 3 }],
  ["both", "stroke", "2px rgb(1 2 3)", { stroke_width: 2, stroke_color: 0x010203 }],
  ["reverse", "stroke", "red thick", { stroke_width: 5, stroke_color: 0xff0000 }],
  [
    "color-reset",
    "stroke",
    "blue 3px;-webkit-text-stroke:1px",
    { stroke_width: 1, stroke_color: 0x123456 }
  ],
  [
    "width-reset",
    "stroke",
    "blue 3px;-webkit-text-stroke:red",
    { stroke_width: 0, stroke_color: 0xff0000 }
  ],
  [
    "duplicate",
    "stroke",
    "blue 3px;-webkit-text-stroke:1px 2px",
    { stroke_width: 3, stroke_color: 255 }
  ],
  [
    "extra",
    "stroke",
    "blue 3px;-webkit-text-stroke:red thin green",
    { stroke_width: 3, stroke_color: 255 }
  ],
  ["variable", "stroke", "var(--ink)", { stroke_width: 2, stroke_color: 255 }]
] as const) {
  aliasCases.push([
    `ink-${key}`,
    `properties/-webkit-text-${name}`,
    `color:#123456;--ink:blue 2px;-webkit-text-${name}:${value}`,
    expected
  ]);
}
for (const [key, child, expected] of [
  ["inherit", "", { text_fill: 255, stroke_width: 2, stroke_color: 0x123456 }],
  [
    "reset",
    "-webkit-text-fill-color:initial;-webkit-text-stroke:initial",
    { text_fill: 0x123456, stroke_width: 0, stroke_color: 0x123456 }
  ],
  [
    "unset",
    "-webkit-text-fill-color:red;-webkit-text-fill-color:unset;-webkit-text-stroke-width:unset",
    { text_fill: 255, stroke_width: 2 }
  ]
] as const) {
  aliasCases.push([
    `ink-${key}`,
    "properties/-webkit-text-fill-color",
    `.container{color:red;-webkit-text-fill-color:blue;-webkit-text-stroke:2px currentColor}#target{color:#123456;${child}}`,
    expected,
    "sheet"
  ]);
}
