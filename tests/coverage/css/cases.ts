import { aliasCases } from "./aliases.ts";
import { productionCases } from "./productions.ts";
import { valueQueries } from "./value_queries.ts";
import { ruleCases } from "./rule_cases.ts";
import { functionQueries } from "./function_queries.ts";
import { mediaQueries } from "./media_queries.ts";
import { selectorQueries } from "./selector_queries.ts";
import { propertyQueries } from "./property_queries.ts";
import { cases as mediaCases } from "./media.ts";

export const cases = [
  ...aliasCases,
  ...productionCases,
  ...mediaCases,
  ...ruleCases,
  ...mediaQueries,
  ...functionQueries,
  ...selectorQueries,
  ...valueQueries,
  ...propertyQueries,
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
  ["grid", "properties/display", "display:grid", { display_name: "grid" }],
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
  ["sizing-cursor", "properties/cursor", "cursor:ew-resize", { cursor: 27 }],
  ["row-cursor", "properties/cursor", "cursor:row-resize", { cursor: 31 }],
  ["zoom-cursor", "properties/cursor", "cursor:zoom-in", { cursor: 33 }],
  ["default-cursor", "properties/cursor", "cursor:grab;cursor:default", { cursor: 0 }],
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
  ],
  ["calc-min", "functions/min()", "width:min(30px,20px)", { width: 20, width_mode: 1 }],
  ["calc-max", "functions/max()", "width:max(30px,20px)", { width: 30, width_mode: 1 }],
  [
    "calc-clamp",
    "functions/clamp()",
    "width:clamp(10px,100px,50px)",
    { width: 50, width_mode: 1 }
  ],
  [
    "calc-nested",
    "types/calc-sum",
    "width:calc(min(30px,20px) + 10px)",
    { width: 30, width_mode: 1 }
  ],
  [
    "em-width",
    "types/length",
    "font-size:20px;width:2em",
    { width: 40, width_mode: 1 }
  ],
  [
    "em-width-order",
    "types/length",
    "width:2em;font-size:20px",
    { width: 40, width_mode: 1 }
  ],
  ["rem-width", "types/length", "width:2rem", { width: 32, width_mode: 1 }],
  [
    "viewport-units",
    "types/length",
    ".card{width:50vmin;height:10vmax}",
    { width: 180, width_mode: 1, height: 76, height_mode: 1 },
    "narrow"
  ],
  [
    "font-size-em",
    "properties/font-size",
    ".container{font-size:20px}",
    { size: 40 },
    "sheet",
    "font-size:2em"
  ],
  [
    "font-size-percent",
    "properties/font-size",
    ".container{font-size:20px}",
    { size: 30 },
    "sheet",
    "font-size:150%"
  ],
  [
    "line-height-percent",
    "properties/line-height",
    ".card{line-height:150%}",
    { line_height: 24, line_height_relative: 0 },
    "sheet"
  ],
  [
    "inherited-line-height-percent",
    "properties/line-height",
    ".container{font-size:20px;line-height:150%}.card{font-size:10px}",
    { line_height: 30, line_height_relative: 0, size: 10 },
    "sheet"
  ],
  [
    "line-height-em",
    "properties/line-height",
    "font-size:20px;line-height:1.2em",
    { line_height: 24, line_height_relative: 0 }
  ],
  [
    "letter-spacing-em",
    "properties/letter-spacing",
    "font-size:10px;letter-spacing:0.2em",
    { letter_spacing: 2 }
  ],
  [
    "named-color-rebeccapurple",
    "types/named-color",
    "color:rebeccapurple",
    { color: 0x663399 }
  ],
  [
    "hex-alpha-background",
    "types/hex-color",
    "background:#12345680",
    { bg: 0x81123456 }
  ],
  [
    "rgb-modern-alpha-background",
    "functions/rgb()",
    "background:rgb(18 52 86 / 50%)",
    { bg: 0x81123456 }
  ],
  [
    "rgba-legacy-background",
    "functions/rgba()",
    "background:rgba(18,52,86,0.5)",
    { bg: 0x81123456 }
  ],
  ["hsl-color", "functions/hsl()", "color:hsl(120,100%,50%)", { color: 0x00ff00 }],
  [
    "hsl-modern-color",
    "types/modern-hsl-syntax",
    "color:hsl(120 100% 50%)",
    { color: 0x00ff00 }
  ],
  [
    "color-mix",
    "functions/color-mix()",
    "color:color-mix(in srgb, red, blue)",
    { color: 0x800080 }
  ],
  [
    "currentcolor-background",
    "types/color",
    ".container{color:#123456}",
    { bg: 0x123456 },
    "sheet",
    "background:currentcolor"
  ],
  [
    "color-inherit",
    "properties/color",
    ".container{color:#123456}",
    { color: 0x123456 },
    "sheet",
    "color:inherit"
  ],
  [
    "width-initial",
    "properties/width",
    "width:20px;width:initial",
    { width: 0, width_mode: 0 }
  ],
  [
    "width-unset",
    "properties/width",
    "width:20px;width:unset",
    { width: 0, width_mode: 0 }
  ],
  ["position-absolute", "properties/position", "position:absolute", { position: 2 }],
  ["position-fixed", "properties/position", "position:fixed", { position: 3 }],
  ["position-relative", "properties/position", "position:relative", { position: 1 }],
  [
    "inset-longhand",
    "properties/top",
    "top:5px;left:7px;bottom:9px",
    { inset: [5, 0, 9, 7], inset_mode: [1, 0, 1, 1] }
  ],
  [
    "inset-shorthand",
    "properties/inset",
    "inset:10px 20px",
    { inset: [10, 20, 10, 20], inset_mode: [1, 1, 1, 1] }
  ],
  [
    "inset-auto",
    "properties/inset",
    "inset:auto;top:12px",
    { inset: [12, 0, 0, 0], inset_mode: [1, 0, 0, 0] }
  ],
  [
    "z-index-negative",
    "properties/z-index",
    "z-index:-3",
    { z_index: -3, z_index_set: 1 }
  ],
  [
    "z-index-auto",
    "properties/z-index",
    "z-index:auto;z-index:4",
    { z_index: 4, z_index_set: 1 }
  ],
  ["flex-wrap-values", "properties/flex-wrap", "flex-wrap:wrap", { wrap: 1 }],
  ["flex-wrap-reverse", "properties/flex-wrap", "flex-wrap:wrap-reverse", { wrap: 2 }],
  [
    "flex-direction-row-reverse",
    "properties/flex-direction",
    "flex-direction:row-reverse",
    { direction: 2 }
  ],
  [
    "flex-direction-column-reverse",
    "properties/flex-direction",
    "flex-direction:column-reverse",
    { direction: 3 }
  ],
  [
    "flex-flow-shorthand",
    "properties/flex-flow",
    "flex-flow:column wrap",
    { direction: 1, wrap: 1 }
  ],
  [
    "gap-two-values",
    "properties/gap",
    "gap:4px 8px",
    { row_gap: 4, column_gap: 8, gap: 4 }
  ],
  [
    "row-column-gap",
    "properties/row-gap",
    "row-gap:3px;column-gap:5px",
    { row_gap: 3, column_gap: 5 }
  ],
  [
    "align-self-center",
    "properties/align-self",
    "align-self:center",
    { align_self: 1 }
  ],
  [
    "align-self-end",
    "properties/align-self",
    "align-self:flex-end;align-self:auto",
    { align_self: 0 }
  ],
  ["order-negative", "properties/order", "order:-2", { order: -2 }],
  [
    "justify-space-evenly",
    "properties/justify-content",
    "justify-content:space-evenly",
    { justify: 5 }
  ],
  [
    "align-content-between",
    "properties/align-content",
    "align-content:space-between",
    { align_content: 4 }
  ],
  [
    "first-child-matches-only-child",
    "selectors/:first-child",
    ".card:first-child{width:31px}",
    { width: 31 },
    "sheet"
  ],
  [
    "first-child-middle-fails",
    "selectors/:first-child",
    ".card:first-child{width:31px}.card{width:10px}",
    { width: 10 },
    "middle"
  ],
  [
    "last-child-matches-only-child",
    "selectors/:last-child",
    ".card:last-child{width:32px}",
    { width: 32 },
    "sheet"
  ],
  [
    "only-child-matches",
    "selectors/:only-child",
    ".card:only-child{width:33px}",
    { width: 33 },
    "sheet"
  ],
  [
    "nth-child-second",
    "selectors/:nth-child()",
    ".card:nth-child(2){width:34px}.card:nth-child(1){width:9px}",
    { width: 34 },
    "middle"
  ],
  [
    "nth-child-odd",
    "selectors/:nth-child()",
    ".card:nth-child(odd){width:35px}",
    { width: 35 },
    "sheet"
  ],
  [
    "nth-child-an-b",
    "selectors/:nth-child()",
    ".card:nth-child(2n){width:36px}.card:nth-child(odd){width:8px}",
    { width: 36 },
    "middle"
  ],
  [
    "empty-matches-no-text",
    "selectors/:empty",
    ".card:empty{width:37px}",
    { width: 37 },
    "sheet"
  ],
  [
    "not-matches",
    "selectors/:not()",
    ".card:not(.other){width:38px}",
    { width: 38 },
    "sheet"
  ],
  [
    "not-fails-on-match",
    "selectors/:not()",
    ".card:not(.selected){width:39px}.card{width:11px}",
    { width: 11 },
    "sheet"
  ],
  [
    "not-specificity",
    "selectors/:not()",
    "#target:not(.other){width:40px}.card{width:12px}",
    { width: 40 },
    "sheet"
  ],
  [
    "is-matches-list",
    "selectors/:is()",
    ".card:is(.selected,.other){width:41px}",
    { width: 41 },
    "sheet"
  ],
  [
    "is-specificity-beats-class",
    "selectors/:is()",
    ".card{width:13px}:is(.card.selected){width:42px}",
    { width: 42 },
    "sheet"
  ],
  [
    "text-transform-uppercase",
    "properties/text-transform",
    "text-transform:uppercase",
    { text_transform: 1 }
  ],
  [
    "text-transform-none",
    "properties/text-transform",
    "text-transform:uppercase;text-transform:none",
    { text_transform: 0 }
  ],
  [
    "visibility-hidden",
    "properties/visibility",
    "visibility:hidden",
    { visibility: 1 }
  ],
  [
    "visibility-inherits-hidden",
    "properties/visibility",
    ".container{visibility:hidden}",
    { visibility: 1 },
    "sheet"
  ],
  [
    "text-decoration-underline",
    "properties/text-decoration",
    "text-decoration:underline",
    { decoration: 1, decoration_set: 1 }
  ],
  [
    "text-decoration-line-through",
    "properties/text-decoration",
    "text-decoration:line-through",
    { decoration: 2, decoration_set: 1 }
  ],
  [
    "text-decoration-color",
    "properties/text-decoration",
    "text-decoration:underline #123456",
    { decoration: 1, decoration_color: 0x123456, decoration_set: 1 }
  ],
  [
    "text-decoration-none",
    "properties/text-decoration",
    "text-decoration:underline;text-decoration:none",
    { decoration: 0, decoration_set: 1 }
  ],
  ["white-space-pre", "properties/white-space", "white-space:pre", { white_space: 2 }],
  [
    "white-space-pre-wrap",
    "properties/white-space",
    "white-space:pre-wrap",
    { white_space: 3 }
  ],
  [
    "white-space-pre-line",
    "properties/white-space",
    "white-space:pre-line",
    { white_space: 4 }
  ],
  [
    "grid-template-columns",
    "properties/grid-template-columns",
    "display:grid;grid-template-columns:100px 1fr 20%",
    { display_name: "grid" }
  ],
  [
    "grid-column-lines",
    "properties/grid-column",
    "grid-column:2 / 4",
    { grid_column: [2, 4] }
  ],
  ["grid-row-line", "properties/grid-row", "grid-row:3", { grid_row: [3, 0] }],
  [
    "justify-items-center",
    "properties/justify-items",
    "justify-items:center",
    { justify_items: 2 }
  ],
  [
    "place-items",
    "properties/place-items",
    "place-items:end center",
    { align: 2, justify_items: 2 }
  ],
  ["object-fit-none", "properties/object-fit", "object-fit:none", { object_fit: 3 }],
  [
    "object-fit-scale-down",
    "properties/object-fit",
    "object-fit:scale-down",
    { object_fit: 4 }
  ],
  [
    "text-decoration-overline",
    "properties/text-decoration-line",
    "text-decoration-line:underline overline",
    { decoration: 33, decoration_set: 1 }
  ],
  [
    "text-underline-offset-px",
    "properties/text-underline-offset",
    "text-underline-offset:6px",
    { underline_offset: [1, 6] }
  ],
  [
    "text-underline-offset-percent",
    "properties/text-underline-offset",
    "text-underline-offset:50%",
    { underline_offset: [2, 0.5] }
  ],
  [
    "text-underline-offset-inherited",
    "properties/text-underline-offset",
    ".container{text-underline-offset:3px}",
    { underline_offset: [1, 3] },
    "sheet"
  ],
  [
    "text-underline-offset-auto",
    "properties/text-underline-offset",
    "text-underline-offset:6px;text-underline-offset:auto",
    { underline_offset: [0, 0] }
  ],
  [
    "rotate-angle",
    "properties/rotate",
    "rotate:20deg",
    { individual: [2, 0, 0, 20, 0, 0] }
  ],
  [
    "rotate-axis-ignored",
    "properties/rotate",
    "rotate:x 20deg",
    { individual: [0, 0, 0, 0, 0, 0] }
  ],
  [
    "scale-one",
    "properties/scale",
    "scale:1.25",
    { individual: [4, 0, 0, 0, 1.25, 1.25] }
  ],
  [
    "scale-two",
    "properties/scale",
    "scale:2 50%",
    { individual: [4, 0, 0, 0, 2, 0.5] }
  ],
  [
    "translate-lengths",
    "properties/translate",
    "translate:10px -6px",
    { individual: [1, 10, -6, 0, 0, 0] }
  ],
  [
    "individual-none",
    "properties/rotate",
    "rotate:20deg;scale:2;rotate:none",
    { individual: [4, 0, 0, 20, 2, 2] }
  ],
  [
    "light-dark-light",
    "functions/light-dark()",
    "color:light-dark(#111111, #eeeeee)",
    { color: 0x111111 }
  ],
  [
    "light-dark-dark",
    "functions/light-dark()",
    "color-scheme:dark;color:light-dark(#111111, #eeeeee)",
    { color: 0xeeeeee }
  ],
  [
    "light-dark-later-scheme",
    "functions/light-dark()",
    "color:light-dark(#111111, #eeeeee);color-scheme:dark",
    { color: 0xeeeeee }
  ],
  [
    "light-dark-overridden-scheme",
    "functions/light-dark()",
    "color-scheme:light;color:light-dark(red,blue);color-scheme:dark",
    { color: 0x0000ff }
  ],
  [
    "light-dark-inherited-scheme",
    "functions/light-dark()",
    ".container{color-scheme:dark}.card{background:light-dark(#111111, #eeeeee)}",
    { bg: 0xeeeeee },
    "sheet"
  ],
  [
    "grid-area-name",
    "properties/grid-template-areas",
    '.container{display:grid;grid-template-areas:"a b" "c d"}.card{grid-area:d}',
    { grid_row: [2, 3], grid_column: [2, 3] },
    "sheet"
  ],
  [
    "grid-column-start-name",
    "properties/grid-column",
    '.container{display:grid;grid-template-areas:"a b" "c d"}.card{grid-column:b-start}',
    { grid_column: [2, 0] },
    "sheet"
  ],
  [
    "grid-row-start-name",
    "properties/grid-row",
    '.container{display:grid;grid-template-areas:"a a" "b b"}.card{grid-row:b-start}',
    { grid_row: [2, 0] },
    "sheet"
  ],
  [
    "grid-area-unknown",
    "properties/grid-area",
    '.container{display:grid;grid-template-areas:"a b"}.card{grid-area:z}',
    { grid_row: [0, 0], grid_column: [0, 0] },
    "sheet"
  ]
] as const;
