import { cases as mediaCases } from "./media.ts";

export const cases = [
  ...mediaCases,
  ["width-px", "properties/width", "width:123px", { width: 123, width_mode: 1 }],
  ["width-percent", "properties/width", "width:50%", { width: 50, width_mode: 2 }],
  ["height-px", "properties/height", "height:64px", { height: 64, height_mode: 1 }],
  [
    "overflow-clip",
    "properties/overflow",
    "overflow:clip",
    { overflow_x: 1, overflow_y: 1 }
  ],
  [
    "overflow-unset",
    "properties/overflow",
    "overflow:clip;overflow:unset",
    { overflow_x: 0, overflow_y: 0 }
  ],
  [
    "overflow-not-inherited",
    "properties/overflow",
    ".container{overflow:clip}",
    { overflow_x: 0, overflow_y: 0 },
    "sheet"
  ],
  [
    "overflow-explicit-inherit",
    "properties/overflow",
    ".container{overflow:clip}.card{overflow:inherit}",
    { overflow_x: 1, overflow_y: 1 },
    "sheet"
  ],
  [
    "overflow-auto",
    "properties/overflow",
    "overflow:auto",
    { overflow_x: 4, overflow_y: 4 }
  ],
  [
    "overflow-hidden",
    "properties/overflow",
    "overflow:hidden",
    { overflow_x: 3, overflow_y: 3 }
  ],
  [
    "overflow-scroll",
    "properties/overflow",
    "overflow:scroll",
    { overflow_x: 5, overflow_y: 5 }
  ],
  [
    "overflow-pair",
    "properties/overflow",
    "overflow:hidden scroll",
    { overflow_x: 3, overflow_y: 5 }
  ],
  [
    "overflow-y-auto",
    "properties/overflow-y",
    "overflow-y:auto",
    { overflow_x: 4, overflow_y: 4 }
  ],
  [
    "overflow-x-clip",
    "properties/overflow-x",
    "overflow-x:clip",
    { overflow_x: 1, overflow_y: 0 }
  ],
  [
    "overflow-clip-computes-hidden",
    "properties/overflow",
    "overflow:clip auto",
    { overflow_x: 3, overflow_y: 4 }
  ],
  [
    "margin-four",
    "properties/margin",
    "margin:1px 2px 3px 4px",
    { margin: [1, 2, 3, 4] }
  ],
  [
    "padding-three",
    "properties/padding",
    "padding:1px 2px 3px",
    { padding: [1, 2, 3, 2] }
  ],
  [
    "background-color",
    "properties/background-color",
    "background-color:#123456",
    { bg: 0x123456 }
  ],
  ["background-solid", "properties/background", "background:#abcdef", { bg: 0xabcdef }],
  ["color-hex", "properties/color", "color:#abc", { color: 0xaabbcc }],
  [
    "accent-color",
    "properties/accent-color",
    "accent-color:#069",
    { accent: 0x006699 }
  ],
  ["font-size-rem", "properties/font-size", "font-size:2rem", { size: 32 }],
  ["font-weight-bold", "properties/font-weight", "font-weight:bold", { weight: 70 }],
  ["font-style-italic", "properties/font-style", "font-style:italic", { italic: 1 }],
  ["display-flex", "properties/display", "display:flex", { display: 2 }],
  [
    "direction-column",
    "properties/flex-direction",
    "flex-direction:column",
    { direction: 1 }
  ],
  [
    "justify-between",
    "properties/justify-content",
    "justify-content:space-between",
    { justify: 3 }
  ],
  ["align-center", "properties/align-items", "align-items:center", { align: 1 }],
  ["gap-px", "properties/gap", "gap:12px", { gap: 12 }],
  ["grow-integer", "properties/flex-grow", "flex-grow:2", { grow: 2 }],
  ["grow-fraction", "properties/flex-grow", "flex-grow:0.5", { grow: 0.5 }],
  ["radius-px", "properties/border-radius", "border-radius:12px", { radius: 12 }],
  [
    "border-solid",
    "properties/border",
    "border:2px solid #123456",
    { border: 2, border_color: 0x123456 }
  ],
  ["border-width", "properties/border-width", "border-width:3px", { border: 3 }],
  [
    "border-color",
    "properties/border-color",
    "border-color:#123456",
    { border_color: 0x123456 }
  ],
  ["max-width", "properties/max-width", "max-width:640px", { max_width: 640 }],
  ["grid", "properties/display", "display:grid", { display: "grid" }],
  ["color-modern-rgb", "properties/color", "color:rgb(10 20 30)", { color: 0x0a141e }],
  [
    "calc-width",
    "functions/calc()",
    "width:calc(10px + 20px)",
    { width: 30, width_mode: 1 }
  ],
  [
    "id-specificity",
    "types/id-selector",
    "#target{width:25px}.card{width:50px}",
    { width: 25 },
    "sheet"
  ],
  [
    "class-selector",
    "types/class-selector",
    ".card{width:27px}",
    { width: 27 },
    "sheet"
  ],
  ["child-selector", "selectors/>", "main > div{width:29px}", { width: 29 }, "sheet"],
  [
    "cascade-source-order",
    "properties/width",
    ".card{width:10px}.card{width:30px}",
    { width: 30 },
    "sheet"
  ],
  [
    "important",
    "properties/width",
    "#target{width:10px!important}#target{width:20px}",
    { width: 10 },
    "sheet"
  ],
  [
    "important-specificity",
    "properties/width",
    "#target{width:20px}.card{width:10px!important}",
    { width: 10 },
    "sheet"
  ],
  [
    "important-source-order",
    "properties/width",
    ".card{width:10px!important}.card{width:20px!important}",
    { width: 20 },
    "sheet"
  ],
  [
    "important-same-block",
    "properties/width",
    "width:10px!important;width:20px",
    { width: 10 }
  ],
  [
    "important-invalid-value",
    "properties/width",
    "width:20px;width:invalid!important",
    { width: 20 }
  ],
  [
    "important-shorthand",
    "properties/padding",
    "padding:1px!important;padding-left:9px",
    { padding: [1, 1, 1, 1] }
  ],
  [
    "important-longhand",
    "properties/padding",
    "padding:1px;padding-left:9px!important;padding:3px",
    { padding: [3, 3, 3, 9] }
  ],
  [
    "important-root-variable",
    "types/custom-property-name",
    ":root{--n:10px!important;--n:20px}#target{width:var(--n)}",
    { width: 10 },
    "sheet"
  ],
  [
    "important-variable-specificity",
    "types/custom-property-name",
    "#target{--n:20px;width:var(--n)}.card{--n:10px!important}",
    { width: 10 },
    "sheet"
  ],
  [
    "important-variable-inheritance",
    "types/custom-property-name",
    ".container{--n:10px!important}.card{--n:20px;width:var(--n)}",
    { width: 20 },
    "sheet"
  ],
  [
    "important-variable-use",
    "types/custom-property-name",
    "--n:10px!important;width:var(--n);width:20px",
    { width: 20 }
  ],
  [
    "important-over-inline",
    "properties/width",
    "#target{width:10px!important}",
    { width: 10 },
    "sheet",
    "width:20px"
  ],
  [
    "important-inline",
    "properties/width",
    "#target{width:10px!important}",
    { width: 20 },
    "sheet",
    "width:20px!important"
  ],
  [
    "important-inline-duplicate",
    "properties/width",
    "#target{width:10px!important}",
    { width: 20 },
    "sheet",
    "width:20px!important;width:30px"
  ],
  [
    "important-inline-variable",
    "types/custom-property-name",
    "#target{--n:10px!important;width:var(--n)}",
    { width: 20 },
    "sheet",
    "--n:20px!important"
  ],
  [
    "important-over-inline-variable",
    "types/custom-property-name",
    "#target{--n:10px!important;width:var(--n)}",
    { width: 10 },
    "sheet",
    "--n:20px"
  ],
  [
    "important-inherited-metric",
    "properties/line-height",
    ".container{line-height:30px!important}.card{line-height:20px}",
    { line_height: 20, line_height_relative: 0 },
    "sheet"
  ],
  [
    "important-comments-case",
    "properties/width",
    "width:10px ! /*note;*/ IMPORTANT /*end*/;width:20px",
    { width: 10 }
  ],
  [
    "important-quoted-value",
    "types/custom-property-name",
    "--unused:'!important; width:999px';width:10px",
    { width: 10 }
  ],
  [
    "important-nested-value",
    "types/custom-property-name",
    "--unused:func(!important; width:999px);width:10px",
    { width: 10 }
  ],
  [
    "important-token-boundary",
    "properties/width",
    "width:10px!importantjunk;width:20px",
    { width: 20 }
  ],
  [
    "important-split-token",
    "properties/width",
    "width:10px!im/**/portant;width:20px",
    { width: 20 }
  ],
  [
    "important-sheet-split-token",
    "properties/width",
    "#target{width:10px!im/**/portant;width:20px}",
    { width: 20 },
    "sheet"
  ],
  [
    "comment-compound-selector",
    "types/class-selector",
    ".card/**/.selected{width:10px}",
    { width: 10 },
    "sheet"
  ],
  [
    "comment-descendant-selector",
    "types/class-selector",
    ".container/**/ .card{width:10px}",
    { width: 10 },
    "sheet"
  ],
  [
    "important-sheet-comments-case",
    "properties/width",
    "#target{width:10px ! /*note;*/ IMPORTANT /*end*/;width:20px}",
    { width: 10 },
    "sheet"
  ],
  [
    "important-invalid-custom-value",
    "types/custom-property-name",
    "--n:10px!important;--n:20px !invalid;width:var(--n)",
    { width: 10 }
  ],
  [
    "attribute-selector",
    "types/attribute-selector",
    "[id]{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "attribute-equals",
    "types/attribute-selector",
    "[id=target]{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "attribute-word",
    "types/attribute-selector",
    "[class~=selected]{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "attribute-prefix",
    "types/attribute-selector",
    "[id^=tar]{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "attribute-suffix",
    "types/attribute-selector",
    "[id$=get]{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "attribute-substring",
    "types/attribute-selector",
    "[id*=arge]{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "attribute-case-insensitive",
    "types/attribute-selector",
    "[id=TARGET i]{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "attribute-quoted-space",
    "types/attribute-selector",
    "[class='card selected']{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "focus-within",
    "selectors/:focus-within",
    ".container:focus-within .card{width:31px}",
    { width: 31 },
    "within"
  ],
  [
    "invalid-declaration-recovery",
    "properties/color",
    "color:nonsense;color:#123456",
    { color: 0x123456 }
  ],
  ["min-width-px", "properties/min-width", "min-width:96px", { min_width: 96 }],
  ["shrink-zero", "properties/flex-shrink", "flex-shrink:0", { shrink: 0 }],
  ["shrink-fraction", "properties/flex-shrink", "flex-shrink:0.5", { shrink: 0.5 }],
  ["resize-cursor", "properties/cursor", "cursor:col-resize", { cursor: 3 }],
  [
    "focus-outline",
    "properties/outline",
    "outline:2px solid #123456",
    { outline: 2, outline_color: 0x123456 }
  ],
  [
    "outline-offset",
    "properties/outline-offset",
    "outline-offset:3px",
    { outline_offset: 3 }
  ],
  [
    "hover-state",
    "selectors/:hover",
    ".card{color:#111111}.card:hover{color:#123456}",
    { color: 0x123456 },
    "hover"
  ],
  [
    "hover-absent",
    "selectors/:hover",
    ".card{color:#111111}.card:hover{color:#123456}",
    { color: 0x111111 },
    "sheet"
  ],
  [
    "pressed-state",
    "selectors/:active",
    ".card:active{color:#123456}",
    { color: 0x123456 },
    "active"
  ],
  [
    "focus-state",
    "selectors/:focus",
    ".card:focus{color:#123456}",
    { color: 0x123456 },
    "focused"
  ],
  [
    "keyboard-focus-state",
    "selectors/:focus-visible",
    ".card:focus-visible{color:#123456}",
    { color: 0x123456 },
    "focused"
  ],
  [
    "disabled-state",
    "selectors/:disabled",
    ".card:disabled{color:#123456}",
    { color: 0x123456 },
    "disabled"
  ],
  [
    "disabled-hover-excluded",
    "selectors/:disabled",
    ".card{color:#111111}.card:enabled:hover{color:#123456}",
    { color: 0x111111 },
    "disabled"
  ],
  [
    "inherited-token",
    "functions/var()",
    ":root{--tone:#111111}.container{--tone:#123456}.card{color:var(--tone)}",
    { color: 0x123456 },
    "sheet"
  ],
  [
    "scoped-token",
    "types/custom-property-name",
    ":root{--tone:#111111}.selected{--tone:#123456}.unrelated{--tone:red}.card{color:var(--tone)}",
    { color: 0x123456 },
    "sheet"
  ],
  ["font-weight-medium", "properties/font-weight", "font-weight:500", { weight: 50 }],
  [
    "line-height-relative",
    "properties/line-height",
    "line-height:1.5",
    { line_height: 1.5, line_height_relative: 1 }
  ],
  [
    "line-height-px",
    "properties/line-height",
    "line-height:24px",
    { line_height: 24, line_height_relative: 0 }
  ],
  [
    "line-height-normal",
    "properties/line-height",
    "line-height:normal",
    { line_height: -1, line_height_relative: 0 }
  ],
  [
    "line-height-zero",
    "properties/line-height",
    "line-height:0",
    { line_height: 0, line_height_relative: 1 }
  ],
  [
    "inherited-line-height",
    "properties/line-height",
    ".container{line-height:1.5}.card{font-size:20px}",
    { line_height: 1.5, line_height_relative: 1, size: 20 },
    "sheet"
  ],
  [
    "letter-spacing",
    "properties/letter-spacing",
    "letter-spacing:0.4px",
    { letter_spacing: 0.4 }
  ],
  ["text-align", "properties/text-align", "text-align:center", { text_align: 1 }],
  ["min-height", "properties/min-height", "min-height:40px", { min_height: 40 }],
  ["max-height", "properties/max-height", "max-height:160px", { max_height: 160 }],
  [
    "box-shadow-alpha",
    "properties/box-shadow",
    "box-shadow:0px 2px 4px -1px rgba(0,0,0,0.2)",
    { shadows: 1, shadow_color: 0x33000000 }
  ],
  [
    "box-shadow-layers",
    "properties/box-shadow",
    "box-shadow:0px 2px 4px #12345680,0px 1px 8px #00000020",
    { shadows: 2, shadow_color: 0x80123456 }
  ],
  [
    "box-shadow-none",
    "properties/box-shadow",
    "box-shadow:0px 2px 4px #00000080;box-shadow:none",
    { shadows: 0 }
  ],
  [
    "where-zero-specificity",
    "selectors/:where()",
    ".card{width:10px}:where(.selected,.other){width:20px}",
    { width: 10 },
    "sheet"
  ],
  [
    "where-ancestor",
    "selectors/:where()",
    ":where(main,.other) div{width:123px}",
    { width: 123 },
    "sheet"
  ],
  [
    "media-wide",
    "atrules/@media",
    ".card{width:10px}@media (min-width:600px){.card{width:20px}}",
    { width: 20 },
    "sheet"
  ],
  [
    "media-narrow",
    "atrules/@media",
    ".card{width:10px}@media (min-width:600px){.card{width:20px}}",
    { width: 10 },
    "narrow"
  ],
  [
    "media-conjunction",
    "atrules/@media",
    "@media (min-width:600px) and (max-height:800px){.card{width:20px}}",
    { width: 20 },
    "sheet"
  ],
  [
    "inline-custom-properties",
    "types/custom-property-name",
    "--tone:#123456;color:var(--tone)",
    { color: 0x123456 }
  ],
  [
    "backdrop-selector",
    "selectors/::backdrop",
    "dialog{background:#ffffff}dialog::backdrop{background:#123456}",
    { bg: 0x123456 },
    "backdrop"
  ],
  [
    "backdrop-where-specificity",
    "selectors/::backdrop",
    ".card::backdrop{background:transparent}:where(dialog)::backdrop{background:#123456}",
    { bg: 0x1000000 },
    "backdrop"
  ],
  [
    "backdrop-ancestor",
    "selectors/::backdrop",
    "main > dialog::backdrop{background:#123456}",
    { bg: 0x123456 },
    "backdrop"
  ],
  [
    "backdrop-own-token",
    "selectors/::backdrop",
    "dialog::backdrop{--shade:#123456;background:var(--shade)}",
    { bg: 0x123456 },
    "backdrop"
  ],
  [
    "backdrop-inheritance",
    "selectors/::backdrop",
    ".container{--shade:#ffffff;line-height:2;text-align:center}dialog::backdrop{background:var(--shade,#123456)}",
    { bg: 0xffffff, line_height: 2, text_align: 1 },
    "backdrop"
  ],
  [
    "backdrop-origin-token",
    "selectors/::backdrop",
    "dialog{--shade:#123456;background:#abcdef}dialog::backdrop{background:var(--shade)}",
    { bg: 0x123456 },
    "backdrop"
  ],
  [
    "backdrop-inline-origin",
    "selectors/::backdrop",
    "dialog::backdrop{background:var(--shade)}",
    { bg: 0x654321 },
    "backdrop",
    "--shade:#654321;background:#abcdef"
  ],
  [
    "backdrop-root-token",
    "selectors/::backdrop",
    ":root{--shade:#123456}dialog::backdrop{background:var(--shade)}",
    { bg: 0x123456 },
    "backdrop"
  ],
  [
    "backdrop-keeps-element-style",
    "selectors/::backdrop",
    ".card{background:#123456}.card::backdrop{background:#ffffff}",
    { bg: 0x123456 },
    "sheet"
  ]
] as const;
