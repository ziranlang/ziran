// Conversion expectations use independent colorimetric reference values.
// Native output is 8-bit sRGB; matrix conversion allows one channel code point.
type Case = {
  id: string;
  feature: string;
  text: string;
  rgb?: number[];
  alpha?: number;
};
const color = (
  id: string,
  feature: string,
  text: string,
  rgb: number[],
  alpha = 255
): Case => ({ id: "color-" + id, feature, text, rgb, alpha });
const invalid = (id: string, text: string): Case => ({
  id: "color-reject-" + id,
  feature: "types/color-function",
  text
});
export const cases: Case[] = [
  color("hwb", "functions/hwb()", "hwb(120 20% 30%)", [51, 179, 51]),
  color("hwb-normalize", "functions/hwb()", "hwb(120 80% 80%)", [128, 128, 128]),
  color("lab", "functions/lab()", "lab(50% 0 0)", [119, 119, 119]),
  color("lch", "functions/lch()", "lch(50% 0 120)", [119, 119, 119]),
  color("oklab", "functions/oklab()", "oklab(50% 0 0)", [99, 99, 99]),
  color("oklch", "functions/oklch()", "oklch(.5 0 270deg)", [99, 99, 99]),
  color("function", "types/color-function", "oklch(.5 0 270deg)", [99, 99, 99]),
  color("srgb", "functions/color()", "color(srgb 1 .5 0)", [255, 128, 0]),
  color("predefined", "types/predefined-rgb", "color(srgb .2 .4 .6)", [51, 102, 153]),
  color(
    "predefined-params",
    "types/predefined-rgb-params",
    "color(srgb 20% 40% 60%)",
    [51, 102, 153]
  ),
  color(
    "space-params",
    "types/colorspace-params",
    "color(srgb 20% 40% 60%)",
    [51, 102, 153]
  ),
  color("linear", "functions/color()", "color(srgb-linear .5 .5 .5)", [188, 188, 188]),
  color("p3", "functions/color()", "color(display-p3 .5 .5 .5)", [128, 128, 128]),
  color(
    "p3-linear",
    "functions/color()",
    "color(display-p3-linear .5 .5 .5)",
    [188, 188, 188]
  ),
  color("a98", "functions/color()", "color(a98-rgb .5 .5 .5)", [129, 129, 129]),
  color(
    "prophoto",
    "functions/color()",
    "color(prophoto-rgb .5 .5 .5)",
    [146, 146, 146]
  ),
  color("rec2020", "functions/color()", "color(rec2020 .5 .5 .5)", [139, 139, 139]),
  color("xyz", "types/xyz-space", "color(xyz 0 0 0)", [0, 0, 0]),
  color(
    "xyz-d65",
    "types/xyz-params",
    "color(xyz-d65 .9504559270516716 1 1.0890577507598784)",
    [255, 255, 255]
  ),
  color(
    "xyz-d50",
    "functions/color()",
    "color(xyz-d50 .9642956764295677 1 .8251046025104601)",
    [255, 255, 255]
  ),
  color(
    "rectangular",
    "types/rectangular-color-space",
    "color-mix(in srgb, red, blue)",
    [128, 0, 128]
  ),
  color("space", "types/color-space", "color-mix(in srgb, red, blue)", [128, 0, 128]),
  color(
    "interpolation",
    "types/color-interpolation-method",
    "color-mix(in srgb-linear, black, white)",
    [188, 188, 188]
  ),
  color(
    "mix-alpha-premultiply",
    "functions/color-mix()",
    "color-mix(in srgb, transparent, red)",
    [255, 0, 0],
    128
  ),
  color(
    "mix-underweight",
    "functions/color-mix()",
    "color-mix(in srgb, red 20%, blue 20%)",
    [128, 0, 128],
    102
  ),
  color(
    "mix-overweight",
    "functions/color-mix()",
    "color-mix(in srgb, red 80%, blue 80%)",
    [128, 0, 128]
  ),
  color(
    "mix-default-weight",
    "functions/color-mix()",
    "color-mix(in srgb, red 25%, blue)",
    [64, 0, 191]
  ),
  color(
    "mix-nested",
    "functions/color-mix()",
    "color-mix(in srgb, color-mix(in srgb, red, blue), white)",
    [191, 128, 191]
  ),
  color(
    "missing-component",
    "types/color-function",
    "color-mix(in srgb, rgb(none 0 0), rgb(255 0 0))",
    [255, 0, 0]
  ),
  color("missing-alpha", "types/color-function", "rgb(255 0 0 / none)", [255, 0, 0], 0),
  color(
    "alpha-clamp-upper",
    "types/alpha-value for <color>",
    "rgb(255 0 0 / 200%)",
    [255, 0, 0]
  ),
  color(
    "alpha-clamp-lower",
    "types/alpha-value for <color>",
    "rgb(255 0 0 / -1)",
    [255, 0, 0],
    0
  ),
  color("channel-clamp", "functions/rgb()", "rgb(-10% 200% 0%)", [0, 255, 0]),
  color("numeric-channel", "functions/rgb()", "rgb(calc(120 + 8) 0 0)", [128, 0, 0]),
  color(
    "numeric-alpha",
    "functions/rgb()",
    "rgb(255 0 0 / calc(1 / 2))",
    [255, 0, 0],
    128
  ),
  color("hue-unit", "functions/hsl()", "hsl(.5turn 100% 50%)", [0, 255, 255]),
  color("hue-negative", "functions/hsl()", "hsl(-120deg 100% 50%)", [0, 0, 255]),
  color(
    "hue-calc",
    "functions/hsl()",
    "hsl(calc(.5turn + 60deg) 100% 50%)",
    [0, 0, 255]
  ),
  color("escaped-function", "functions/rgb()", "r\\67 b(255 0 0)", [255, 0, 0]),
  color("escaped-name", "types/named-color", "rebeccap\\75 rple", [102, 51, 153]),
  color("current-context", "types/color", "currentColor", [18, 52, 86]),
  color("short-hex-alpha", "types/hex-color", "#f008", [255, 0, 0], 136),
  color("long-hex-alpha", "types/hex-color", "#ff000080", [255, 0, 0], 128),
  color("lab-alpha", "functions/lab()", "lab(50% 0 0 / .5)", [119, 119, 119], 128),
  color("oklab-alpha", "functions/oklab()", "oklab(.5 0 0 / 25%)", [99, 99, 99], 64),
  invalid("empty", "rgb()"),
  invalid("missing-channel", "rgb(1 2)"),
  invalid("no-separator", "rgb(1.2.3)"),
  invalid("legacy-mixed-units", "rgb(10%, 20, 30%)"),
  invalid("legacy-none", "rgb(none, 0, 0)"),
  invalid("legacy-slash", "rgb(1, 2, 3 / .5)"),
  invalid("legacy-modern-mix", "hsl(120, 100% 50%)"),
  invalid("trailing", "rgb(1 2 3)junk"),
  invalid("unit", "rgb(1px 2 3)"),
  invalid("angle", "hwb(10px 20% 30%)"),
  invalid("lab-angle", "lab(50% 20deg 30)"),
  invalid("color-space", "color(unknown 1 0 0)"),
  invalid("color-comma", "color(srgb, 1, 0, 0)"),
  invalid("color-no-space", "color(srgb.2 .3 .4)"),
  invalid("mix-zero", "color-mix(in srgb, red 0%, blue 0%)"),
  invalid("mix-negative", "color-mix(in srgb, red -10%, blue)"),
  invalid("mix-high", "color-mix(in srgb, red 110%, blue)"),
  invalid("mix-trailing", "color-mix(in srgb, red, blue)junk"),
  invalid("mix-extra", "color-mix(in srgb, red, blue, white)"),
  invalid("mix-unsupported-space", "color-mix(in oklab, red, blue)"),
  invalid("nonfinite", "rgb(1e400 0 0)"),
  invalid("bad-hex", "#ggg"),
  invalid("too-long-hex", "#12345"),
  invalid("too-deep", "color-mix(in srgb, red, ".repeat(20) + "blue" + ")".repeat(20))
];

cases.push(
  color(
    "lab-red",
    "functions/lab()",
    "lab(54.2917337686 80.8124553179 69.8850403235)",
    [255, 0, 0]
  ),
  color(
    "lch-red",
    "functions/lch()",
    "lch(54.2917337686 106.83900131 40.85261277)",
    [255, 0, 0]
  ),
  color(
    "oklab-red",
    "functions/oklab()",
    "oklab(.62795536 .22486306 .1258463)",
    [255, 0, 0]
  ),
  color(
    "oklch-red",
    "functions/oklch()",
    "oklch(.62795536 .2576833 29.233885)",
    [255, 0, 0]
  ),
  color("p3-red", "functions/color()", "color(display-p3 1 0 0)", [255, 0, 0]),
  color(
    "xyz-red",
    "types/xyz-params",
    "color(xyz-d65 .4123907993 .2126390059 .0193308187)",
    [255, 0, 0]
  ),
  invalid("alpha-length", "rgb(1 2 3 / 4px)")
);

export const styleCases: readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?
][] = [
  [
    "color-final-currentcolor",
    "properties/color",
    "background:currentColor;color:red",
    { bg: 0xff0000, color: 0xff0000 }
  ],
  [
    "color-important-currentcolor",
    "properties/color",
    ".card{background:currentColor;color:blue}#target{color:red!important}",
    { bg: 0xff0000, color: 0xff0000 },
    "sheet"
  ],
  [
    "color-self-currentcolor-inherits",
    "properties/color",
    "main{color:red}.card{color:blue;color:currentColor}",
    { color: 0xff0000 },
    "sheet"
  ],
  [
    "color-shadow-modern",
    "properties/box-shadow",
    "box-shadow:1px 2px hwb(120 0% 0% / .5)",
    { shadow_color: 0x8000ff00 }
  ],
  [
    "color-shadow-current",
    "properties/box-shadow",
    "box-shadow:1px 2px currentColor;color:red",
    { shadow_color: 0xffff0000 }
  ],
  [
    "color-background-cie",
    "functions/lab()",
    "background:lab(50% 0 0)",
    { bg: 0x777777 }
  ],
  [
    "color-bg-alpha",
    "functions/oklab()",
    "background:oklab(.5 0 0 / .5)",
    { bg: 0x81636363 }
  ],
  [
    "color-nested-invalid-rollback",
    "functions/color-mix()",
    "color:red;color:color-mix(in srgb, red 0%, blue 0%)",
    { color: 0xff0000 }
  ]
];
