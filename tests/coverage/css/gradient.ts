type Case = {
  id: string;
  feature: string;
  text: string;
  point?: number[];
  size?: number[];
  rgb?: number[];
  alpha?: number;
};
export const cases: Case[] = [];

function sample(
  id: string,
  feature: string,
  text: string,
  rgb: number[],
  point = [50, 50],
  size = [100, 100],
  alpha = 255
) {
  cases.push({ id: "gradient-" + id, feature, text, rgb, point, size, alpha });
}

sample(
  "linear",
  "functions/linear-gradient()",
  "linear-gradient(red,blue)",
  [128, 0, 128]
);
sample(
  "radial",
  "functions/radial-gradient()",
  "radial-gradient(circle closest-side,red,blue)",
  [255, 0, 0]
);
sample(
  "conic",
  "functions/conic-gradient()",
  "conic-gradient(red,blue)",
  [191, 0, 64],
  [75, 50]
);
sample(
  "repeat-linear",
  "functions/repeating-linear-gradient()",
  "repeating-linear-gradient(to right,red 0%,blue 20%)",
  [128, 0, 128],
  [30, 50]
);
sample(
  "repeat-radial",
  "functions/repeating-radial-gradient()",
  "repeating-radial-gradient(circle 100px,red 0%,blue 20%)",
  [128, 0, 128],
  [80, 50]
);
sample(
  "repeat-conic",
  "functions/repeating-conic-gradient()",
  "repeating-conic-gradient(red 0deg,blue 180deg)",
  [128, 0, 128],
  [75, 50]
);
sample("type", "types/gradient", "linear-gradient(to right,red,blue)", [128, 0, 128]);
sample(
  "linear-syntax",
  "types/linear-gradient-syntax",
  "linear-gradient(90deg in srgb,red,blue)",
  [191, 0, 64],
  [25, 50]
);
sample(
  "radial-syntax",
  "types/radial-gradient-syntax",
  "radial-gradient(circle 40px at 25% 75%,red,blue)",
  [128, 0, 128],
  [45, 75]
);
sample(
  "conic-syntax",
  "types/conic-gradient-syntax",
  "conic-gradient(from 90deg at center,red,blue)",
  [64, 0, 191],
  [50, 25]
);
sample(
  "stop-list",
  "types/color-stop-list",
  "linear-gradient(to right,red,green,blue)",
  [128, 64, 0],
  [25, 50]
);
sample(
  "linear-stop",
  "types/linear-color-stop",
  "linear-gradient(to right,red 0%,blue 100%)",
  [128, 0, 128]
);
sample(
  "stop-length",
  "types/color-stop-length",
  "linear-gradient(to right,red 0% 50%,blue 50% 100%)",
  [0, 0, 255]
);
sample(
  "stop",
  "types/color-stop",
  "linear-gradient(to right,red 0px,blue 100px)",
  [128, 0, 128]
);
sample(
  "linear-hint",
  "types/linear-color-hint",
  "linear-gradient(to right,red,25%,blue)",
  [128, 0, 128],
  [25, 50]
);
sample(
  "hint-curve",
  "types/linear-color-hint",
  "linear-gradient(to right,red,25%,blue)",
  [75, 0, 180]
);
sample(
  "angular-list",
  "types/angular-color-stop-list",
  "conic-gradient(red 0deg,blue 360deg)",
  [191, 0, 64],
  [75, 50]
);
sample(
  "angular-stop",
  "types/angular-color-stop",
  "conic-gradient(red 0turn,blue 1turn)",
  [191, 0, 64],
  [75, 50]
);
sample(
  "angular-double",
  "types/color-stop-angle",
  "conic-gradient(red 0deg 90deg,blue 90deg 360deg)",
  [0, 0, 255],
  [75, 50]
);
sample(
  "angular-hint",
  "types/angular-color-hint",
  "conic-gradient(red,90deg,blue)",
  [128, 0, 128],
  [75, 50]
);
sample(
  "circle",
  "types/radial-shape",
  "radial-gradient(circle 40px,red,blue)",
  [128, 0, 128],
  [70, 50]
);
sample(
  "ellipse",
  "types/radial-shape",
  "radial-gradient(ellipse 40px 20px,red,blue)",
  [128, 0, 128],
  [50, 60]
);
sample(
  "radial-size",
  "types/radial-size",
  "radial-gradient(40px 20px,red,blue)",
  [128, 0, 128],
  [70, 50]
);
sample(
  "radial-extent",
  "types/radial-extent",
  "radial-gradient(closest-side circle,red,blue)",
  [128, 0, 128],
  [75, 50]
);
sample(
  "position",
  "types/position",
  "radial-gradient(circle 40px at left top,red,blue)",
  [128, 0, 128],
  [20, 0]
);
sample(
  "position-one",
  "types/position-one",
  "radial-gradient(circle 40px at top,red,blue)",
  [128, 0, 128],
  [50, 20]
);
sample(
  "position-two",
  "types/position-two",
  "radial-gradient(circle 40px at center left,red,blue)",
  [128, 0, 128],
  [20, 50]
);
sample(
  "position-three",
  "types/position-three",
  "radial-gradient(circle 40px at right 10px top,red,blue)",
  [128, 0, 128],
  [70, 0]
);
sample(
  "position-four",
  "types/position-four",
  "radial-gradient(circle 40px at right 10px bottom 20px,red,blue)",
  [128, 0, 128],
  [70, 80]
);
sample(
  "direction-corner",
  "types/side-or-corner",
  "linear-gradient(to top right,red,blue)",
  [0, 0, 255],
  [100, 0],
  [100, 50]
);
sample(
  "corner-opposite",
  "types/side-or-corner",
  "linear-gradient(to top right,red,blue)",
  [255, 0, 0],
  [0, 50],
  [100, 50]
);
sample(
  "linear-light",
  "types/color-interpolation-method",
  "linear-gradient(in srgb-linear,black,white)",
  [188, 188, 188]
);
sample(
  "alpha",
  "types/linear-color-stop",
  "linear-gradient(transparent,red)",
  [255, 0, 0],
  [50, 50],
  [100, 100],
  128
);
sample(
  "calc",
  "types/color-stop-length",
  "linear-gradient(to right,red calc(10px + 10px),blue 80px)",
  [128, 0, 128]
);
sample(
  "length-unit",
  "types/color-stop-length",
  "linear-gradient(to right,red 1.25em,blue 5em)",
  [128, 0, 128]
);
sample(
  "stop-fixup",
  "types/color-stop-list",
  "linear-gradient(to right,red 80%,green 20%,blue 100%)",
  [0, 128, 0],
  [80, 50]
);
sample(
  "before-first",
  "types/color-stop-list",
  "linear-gradient(to right,red 20%,blue 80%)",
  [255, 0, 0],
  [0, 50]
);
sample(
  "after-last",
  "types/color-stop-list",
  "linear-gradient(to right,red 20%,blue 80%)",
  [0, 0, 255],
  [100, 50]
);

for (const [id, text] of [
  ["one-stop", "linear-gradient(red)"],
  ["empty", "linear-gradient()"],
  ["trailing-comma", "linear-gradient(red,blue, )"],
  ["leading-comma", "linear-gradient(,red,blue)"],
  ["empty-stop", "linear-gradient(red,,blue)"],
  ["first-hint", "linear-gradient(20%,red,blue)"],
  ["last-hint", "linear-gradient(red,blue,20%)"],
  ["double-hint", "linear-gradient(red,20%,30%,blue)"],
  ["unknown-color", "linear-gradient(red,future-color)"],
  ["invalid-color", "linear-gradient(rgb(1 2),blue)"],
  ["unsupported-space", "linear-gradient(in future-space,red,blue)"],
  ["duplicate-space", "linear-gradient(in srgb in srgb,red,blue)"],
  ["wrong-angle-dimension", "linear-gradient(10px,red,blue)"],
  ["wrong-stop-dimension", "linear-gradient(red 10deg,blue)"],
  ["wrong-conic-stop", "conic-gradient(red 10px,blue)"],
  ["direction-opposites", "linear-gradient(to left right,red,blue)"],
  ["three-position-values", "linear-gradient(red 0% 20% 30%,blue)"],
  ["circle-percent", "radial-gradient(circle 30%,red,blue)"],
  ["ellipse-one-size", "radial-gradient(ellipse 30px,red,blue)"],
  ["circle-two-sizes", "radial-gradient(circle 30px 40px,red,blue)"],
  ["negative-radius", "radial-gradient(circle -30px,red,blue)"],
  ["extra-extent", "radial-gradient(closest-side farthest-side,red,blue)"],
  ["extent-and-size", "radial-gradient(closest-side 30px,red,blue)"],
  ["empty-position", "radial-gradient(at,red,blue)"],
  ["duplicate-position-axis", "radial-gradient(at right 10px left 20px,red,blue)"],
  ["suffix", "linear-gradient(red,blue) junk"],
  ["unterminated", "linear-gradient(red,blue"],
  ["bracket-mismatch", "linear-gradient(red calc(20px]),blue)"],
  ["overflow", "linear-gradient(red 1e300px,blue)"],
  ["stop-limit", `linear-gradient(${Array(65).fill("red").join(",")})`]
]) {
  cases.push({ id: "gradient-reject-" + id, feature: "types/gradient", text });
}

export const styleCases: (readonly [
  string,
  string,
  string,
  Record<string, unknown>
])[] = [
  [
    "gradient-background-image",
    "properties/background-image",
    "background-image:linear-gradient(red,blue)",
    { gradient: true, gradient_color: 0xff800080 }
  ],
  [
    "gradient-background-shorthand",
    "types/bg-image",
    "background:linear-gradient(red,blue)",
    { gradient: true, gradient_color: 0xff800080 }
  ],
  [
    "gradient-preserve-on-color",
    "properties/background-color",
    "background-image:linear-gradient(red,blue);background-color:white",
    { gradient: true, gradient_color: 0xff800080, bg: 0xffffff }
  ],
  [
    "gradient-reset-on-color-shorthand",
    "properties/background",
    "background-image:linear-gradient(red,blue);background:red",
    { gradient: false, bg: 0xff0000 }
  ],
  [
    "gradient-none",
    "properties/background-image",
    "background-image:linear-gradient(red,blue);background-image:none",
    { gradient: false }
  ],
  [
    "gradient-initial",
    "properties/background-image",
    "background-image:linear-gradient(red,blue);background-image:initial",
    { gradient: false }
  ],
  [
    "gradient-invalid-preserves-image",
    "types/gradient",
    "background-image:linear-gradient(red,blue);background-image:linear-gradient(red,)",
    { gradient: true, gradient_color: 0xff800080 }
  ],
  [
    "gradient-shorthand-invalid-preserves-image",
    "types/gradient",
    "background:linear-gradient(red,blue);background:linear-gradient(red,)",
    { gradient: true, gradient_color: 0xff800080 }
  ],
  [
    "gradient-currentcolor-final",
    "types/color",
    "background:linear-gradient(currentColor,blue);color:red",
    { gradient: true, gradient_color: 0xff800080 }
  ],
  [
    "gradient-var",
    "types/gradient",
    "--image:linear-gradient(red,blue);background-image:var(--image)",
    { gradient: true, gradient_color: 0xff800080 }
  ]
];

sample(
  "zero-period-average",
  "functions/repeating-linear-gradient()",
  "repeating-linear-gradient(red 0px,white 0px,blue 0px)",
  [191, 128, 191]
);
sample(
  "tiny-period-average",
  "functions/repeating-linear-gradient()",
  "repeating-linear-gradient(red 0px,blue 1e-300px)",
  [128, 0, 128]
);
sample(
  "oklab-midpoint",
  "types/color-interpolation-method",
  "linear-gradient(in oklab 90deg,#ef4444,#3b82f6)",
  [167, 117, 165]
);
sample(
  "oklch-shorter-midpoint",
  "types/color-interpolation-method",
  "linear-gradient(in oklch 90deg,#ef4444,#3b82f6)",
  [191, 86, 205]
);
sample(
  "oklch-longer-midpoint",
  "types/hue-interpolation-method",
  "linear-gradient(in oklch longer hue 90deg,#ef4444,#3b82f6)",
  [36, 165, 33]
);
