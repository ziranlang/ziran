import { condition, declaration } from "./queries.ts";

// Exercise individual alternatives in their consuming property. Each control
// changes the named part of the value, so accepting arbitrary tokens fails.
const samples: [string, string, string, string][] = [
  ["anchor-name", "anchor-name", "--button, --icon", "--button, icon"],
  ["anchor-side", "top", "anchor(--menu 25%, 0px)", "anchor(--menu 25px, 0px)"],
  [
    "anchor-size",
    "height",
    "anchor-size(self-block, 5em)",
    "anchor-size(self-depth, 5em)"
  ],
  [
    "animateable-feature",
    "will-change",
    "scroll-position, contents",
    "scroll-position, auto"
  ],
  [
    "auto-repeat",
    "grid-template-columns",
    "repeat(auto-fill, 60px)",
    "repeat(auto, 60px)"
  ],
  [
    "auto-track-list",
    "grid-template-rows",
    "2em repeat(auto-fit, 10px) 3em",
    "2em repeat(auto-fit, 10px) repeat(auto-fill, 2em)"
  ],
  ["axis", "view-timeline-axis", "inline, y", "inline, z"],
  ["baseline-metric", "alignment-baseline", "mathematical", "mathematics"],
  ["baseline-position", "align-self", "last baseline", "last baseline baseline"],
  ["container-name", "container-name", "sidebar panel", "sidebar none"],
  ["display-internal", "display", "table-cell", "table-cell flex"],
  ["display-legacy", "display", "inline-grid", "inline-grid block"],
  ["display-listitem", "display", "block flow-root list-item", "block grid list-item"],
  ["line-name-list", "grid-template-columns", "subgrid [a] [b]", "subgrid [a] 5px"],
  [
    "line-names",
    "grid-template-rows",
    "[header] 3em [body end]",
    "[header] 3em [body 2]"
  ],
  [
    "name-repeat",
    "grid-template-columns",
    "subgrid repeat(2, [col])",
    "subgrid repeat(0, [col])"
  ],
  ["overflow-position", "justify-content", "safe center", "safe space-between"],
  ["position-area", "position-area", "top span-right", "top bottom"],
  ["try-size", "position-try-order", "most-inline-size", "most-size"],
  [
    "try-tactic for position-try-fallbacks",
    "position-try-fallbacks",
    "flip-inline flip-block",
    "flip-inline flip-inline"
  ],

  [
    "autospace",
    "text-autospace",
    "ideograph-alpha ideograph-numeric",
    "ideograph-alpha no-autospace"
  ],
  [
    "common-lig-values",
    "font-variant-ligatures",
    "no-common-ligatures",
    "no-common-ligatures common-ligatures"
  ],
  [
    "contextual-alt-values",
    "font-variant-ligatures",
    "contextual",
    "contextual no-contextual"
  ],
  [
    "discretionary-lig-values",
    "font-variant-ligatures",
    "discretionary-ligatures",
    "discretionary-ligatures no-discretionary-ligatures"
  ],
  ["east-asian-variant-values", "font-variant-east-asian", "jis04", "jis04 jis90"],
  [
    "east-asian-width-values",
    "font-variant-east-asian",
    "full-width",
    "full-width proportional-width"
  ],
  [
    "feature-tag-value for font-feature-settings",
    "font-feature-settings",
    '"liga" off',
    '"liga" 2px'
  ],
  [
    "font-feature-value-name",
    "font-variant-alternates",
    "styleset(display, compact)",
    "styleset(display, 3)"
  ],
  [
    "font-variant-css2",
    "font",
    "small-caps 12px serif",
    "small-caps small-caps 12px serif"
  ],
  ["font-width-css3", "font", "condensed 16px serif", "condensed expanded 16px serif"],
  ["generic-font-script-specific", "font-family", "generic(kai)", "generic(unknown)"],
  [
    "historical-lig-values",
    "font-variant-ligatures",
    "historical-ligatures",
    "historical-ligatures no-historical-ligatures"
  ],
  [
    "numeric-figure-values",
    "font-variant-numeric",
    "oldstyle-nums",
    "oldstyle-nums lining-nums"
  ],
  [
    "numeric-fraction-values",
    "font-variant-numeric",
    "stacked-fractions",
    "stacked-fractions diagonal-fractions"
  ],
  [
    "numeric-spacing-values",
    "font-variant-numeric",
    "tabular-nums",
    "tabular-nums proportional-nums"
  ],
  ["opentype-tag", "font-feature-settings", '"kern" 1', '"kerning" 1'],
  ["palette-identifier for font-palette", "font-palette", "--ocean", "ocean"],
  [
    "spacing-trim",
    "text-spacing-trim",
    "trim-start trim-end",
    "trim-start space-start"
  ],
  ["system-font-family-name", "font", "menu", "menu 2px"],
  ["text-edge", "text-box-edge", "cap alphabetic", "alphabetic cap"],

  ["alt-text", "content", 'url(icon.png) / "Icon"', "url(icon.png) / 3"],
  [
    "attr-type",
    "width",
    "attr(data-w type(<length-percentage>), 2em)",
    "attr(data-w type(<>), 2em)"
  ],
  ["attr-unit", "width", "attr(data-w px, 1px)", "attr(data-w 2px, 1px)"],
  ["content-list", "content", 'open-quote "note" close-quote', 'open-quote "note" 3px'],
  ["content-replacement", "content", "url(icon.svg)", "url(icon.svg) 1x"],
  ["counter", "content", '"Fig. " counter(figure)', '"Fig. " counter()'],
  ["counter-name", "counter-increment", "section 2", "none 2"],
  [
    "counter-style",
    "list-style-type",
    'symbols(numeric "0" "1")',
    "symbols(numeric 0 1)"
  ],
  ["counter-style-name", "content", "counter(item, lower-alpha)", "counter(item, 3px)"],
  ["leader-type", "content", 'leader(".")', "leader(3)"],
  ["quote", "content", "no-open-quote", "no-middle-quote"],
  ["reversed-counter-name", "counter-reset", "reversed(item) 9", "reversed(9) 9"],
  [
    "symbols-type",
    "list-style-type",
    'symbols(alphabetic "A" "B")',
    'symbols(roman "A" "B")'
  ],
  [
    "target",
    "content",
    '"See " target-text(url(#note), content)',
    '"See " target-text(3, content)'
  ],

  ["blend-mode", "mix-blend-mode", "soft-light", "soft-light multiply"],
  [
    "cf-image",
    "background-image",
    "cross-fade(white 20%, url(tile.png))",
    "cross-fade(white 20px, url(tile.png))"
  ],
  ["cmyk-component", "color", "device-cmyk(10% 0 none 1)", "device-cmyk(10% 0 2px 1)"],
  [
    "color-stripe",
    "border-color",
    "stripes(red 20%, blue 1fr)",
    "stripes(red 20% 3px, blue 1fr)"
  ],
  ["compositing-operator", "mask-composite", "subtract, intersect", "subtract, xor"],
  ["coord-box", "offset-path", "view-box", "no-clip"],
  ["deprecated-color", "color", "ActiveBorder", "ActiveBorderText"],
  ["filter-function", "backdrop-filter", "saturate(80%)", "saturate(1em)"],
  ["filter-value-list", "filter", "blur(2px) contrast(2)", "blur(2px), contrast(2)"],
  [
    "hue-interpolation-method",
    "color",
    "color-mix(in hsl longer hue, red, blue)",
    "color-mix(in hsl longer, red, blue)"
  ],
  ["image-1D", "outline-color", "stripes(gold, navy)", "stripes()"],
  [
    "image-set-option",
    "background-image",
    'image-set(url(a.png) 2x type("image/png"))',
    "image-set(url(a.png) 2x 3x)"
  ],
  ["image-src", "background-image", 'image("a.png", red)', "image(1em, red)"],
  [
    "image-tags",
    "background-image",
    "image(ltr url(icon.png), red)",
    "image(ltr rtl url(icon.png), red)"
  ],
  ["isolation-mode", "isolation", "auto", "auto isolate"],
  ["legacy-device-cmyk-syntax", "color", "device-cmyk(0,1,1,0)", "device-cmyk(0,1,1)"],
  [
    "light-dark-color",
    "background-color",
    "light-dark(white, black)",
    "light-dark(white, none)"
  ],
  [
    "light-dark-image",
    "background-image",
    "light-dark(url(light.png), none)",
    "light-dark(url(light.png), red)"
  ],
  [
    "mask-layer",
    "mask",
    "url(a.svg) center / cover no-repeat",
    "url(a.svg) center / cover contain"
  ],
  ["mask-reference", "mask-image", "none, url(#shape)", "none, 42"],
  ["mask-source", "mask-image", "url(#mask)", '"#mask"'],
  ["masking-mode", "mask-mode", "luminance", "luminance alpha"],
  [
    "modern-device-cmyk-syntax",
    "color",
    "device-cmyk(0 0 0 1 / 50%)",
    "device-cmyk(0 0 0 1 50%)"
  ],
  ["paint-box", "mask-origin", "stroke-box", "no-clip"],
  [
    "polar-color-space",
    "color",
    "color-mix(in oklch, red, blue)",
    "color-mix(in oklch2, red, blue)"
  ],
  ["system-color", "color", "CanvasText", "CanvasTextExtra"],
  ["url", "list-style-image", "url(bullet.svg)", '"bullet.svg"'],

  ["basic-shape", "shape-outside", "circle(40%)", "circle(40deg)"],
  [
    "basic-shape-rect",
    "shape-outside",
    "inset(1em 10% round 2px)",
    "inset(1em 10% round)"
  ],
  ["clip-source", "clip-path", "url(#clip)", '"#clip"'],
  ["geometry-box", "clip-path", "fill-box", "fill-box stroke-box"],
  ["offset-path", "offset-path", 'path("M0 0 H100")', "path(0)"],
  ["ray-size", "offset-path", "ray(30deg sides)", "ray(30deg edge)"],
  ["shape", "clip", "rect(auto, 8px, 9px, 1px)", "rect(auto, 8px, 9px, 1deg)"],
  ["shape-box", "shape-outside", "margin-box", "view-box"],
  ["transform-function", "transform", "translate(50%, 1em)", "translate(50%, 1deg)"],
  ["transform-list", "transform", "scale(2) rotate(1turn)", "scale(2), rotate(1turn)"],

  ["compat-auto for appearance", "appearance", "checkbox", "checkbox radio"],
  ["compat-special for appearance", "appearance", "textfield", "textfield button"],
  [
    "cursor-image for cursor",
    "cursor",
    "url(hand.cur) 3 5, pointer",
    "url(hand.cur) 3, pointer"
  ],
  ["cursor-predefined", "cursor", "zoom-in", "zoom-sideways"],
  [
    "event-function",
    "event-trigger-source",
    "pointerenter() / pointerleave()",
    "pointerenter() / pointerleave(2)"
  ],
  ["scroller", "animation-timeline", "scroll(self y)", "scroll(parent y)"],
  [
    "single-animation-composition",
    "animation-composition",
    "accumulate, add",
    "accumulate add"
  ],
  [
    "single-animation-timeline",
    "animation-timeline",
    "--progress, auto",
    "progress, auto"
  ],
  ["timeline-range-name", "animation-range-start", "entry 25%", "start-here 25%"],
  [
    "transition-behavior-value",
    "transition",
    "display 1s allow-discrete",
    "display 1s allow-discrete normal"
  ]
];

const commands: [string, string, string][] = [
  ["move-command", "move to 2px 3px", "move 2px 3px"],
  ["line-command", "line by 1px 3px", "line 1px 3px"],
  ["horizontal-line-command", "hline to right", "hline to bottom"],
  ["vertical-line-command", "vline by 5%", "vline by 5deg"],
  ["arc-command", "arc to 30% 50% of 10px", "arc to 30% 50%"],
  ["arc-size", "arc to 25% 10% of 3px large", "arc to 25% 10% of 3px huge"],
  ["arc-sweep", "arc by 1em 2em of 3px cw", "arc by 1em 2em of 3px up"],
  ["curve-command", "curve to 80% 20% with 50% 0", "curve to 80% 20%"],
  ["smooth-command", "smooth by 20px 5px", "smooth by 20px"],
  ["command-end-point", "line to right bottom", "line by right bottom"],
  [
    "control-point",
    "curve to 10px 10px with left top",
    "curve to 10px 10px with top bottom"
  ],
  ["coordinate-pair", "line by 2px 8%", "line by 2px 8deg"],
  [
    "relative-control-point",
    "curve by 10px 10px with 3px 5px from end",
    "curve by 10px 10px with 3px 5px from bottom"
  ]
];

export const valueQueries = [
  ...samples.map(([name, property, valid, invalid]) =>
    declaration(`types/${name}`, property, valid, invalid)
  ),
  ...commands.map(([name, valid, invalid]) =>
    declaration(
      `types/${name} for shape()`,
      "clip-path",
      `shape(from 0 0, ${valid}, close)`,
      `shape(from 0 0, ${invalid}, close)`
    )
  ),
  condition("types/supports-font-format-fn", "font-format(woff2)", "font-format(123)"),
  condition("types/supports-font-tech-fn", "font-tech(variations)", "font-tech(123)"),
  condition("types/supports-at-rule-fn", "at-rule(@media)", "at-rule(media)")
];
