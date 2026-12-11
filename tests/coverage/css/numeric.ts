// CSS Values and Units mathematical functions. Expected values follow the
// definitions linked by the pinned inventory, independently of the C parser.
type Case = {
  id: string;
  feature: string;
  text: string;
  value?: number;
  unit?: number;
};
const number = 0,
  px = 1,
  percent = 2,
  deg = 3,
  seconds = 4,
  hz = 5,
  dppx = 6;
const valid = (
  id: string,
  feature: string,
  text: string,
  value: number,
  unit = number
): Case => ({ id, feature, text, value, unit });
const invalid = (id: string, text: string): Case => ({
  id,
  feature: "types/calc-sum",
  text
});

export const cases: Case[] = [
  valid(
    "numeric-escaped-function",
    "functions/calc()",
    "c\\61lc(8px + 2p\\78)",
    10,
    px
  ),
  valid("numeric-sum", "types/calc-sum", "calc(8px + 2px - 3px)", 7, px),
  valid("numeric-product", "types/calc-product", "calc(3 * 8px / 2)", 12, px),
  valid("numeric-parenthesized", "types/calc-value", "calc((3px + 5px) * 2)", 16, px),
  valid("numeric-constant", "types/calc-keyword", "calc(pi * 2)", Math.PI * 2),
  valid("numeric-exponent", "types/number", "2.5e2", 250),
  valid("numeric-negative-integer", "types/integer", "-27", -27),
  valid("numeric-percent", "types/percentage", "calc(25% * 2)", 50, percent),
  valid("numeric-absolute-unit", "types/length", "calc(1in + 6pt + 1pc)", 120, px),
  valid("numeric-relative-unit", "types/length-percentage", "calc(2em + 1rem)", 48, px),
  valid("numeric-viewport-min", "types/length", "10vmin", 76, px),
  valid("numeric-viewport-max", "types/length", "10vmax", 100, px),
  valid("numeric-centimeter", "types/length", "2.54cm", 96, px),
  valid("numeric-millimeter", "types/length", "25.4mm", 96, px),
  valid("numeric-quarter-millimeter", "types/length", "101.6q", 96, px),
  valid("numeric-angle", "types/angle", "calc(.5turn + 100grad)", 270, deg),
  valid("numeric-radian", "types/angle", "3.141592653589793rad", 180, deg),
  valid("numeric-time", "types/time", "calc(2s - 250ms)", 1.75, seconds),
  valid("numeric-frequency", "types/frequency", "calc(2kHz + 440Hz)", 2440, hz),
  valid("numeric-resolution", "types/resolution", "192dpi", 2, dppx),
  valid("numeric-resolution-cm", "types/resolution", "37.79527559055118dpcm", 1, dppx),
  valid("numeric-min", "functions/min()", "min(16px, 8px, 12px)", 8, px),
  valid("numeric-max", "functions/max()", "max(-2px, 6px, 4px)", 6, px),
  valid("numeric-clamp", "functions/clamp()", "clamp(10px, 7px, 20px)", 10, px),
  valid(
    "numeric-clamp-inverted",
    "functions/clamp()",
    "clamp(20px, 25px, 10px)",
    20,
    px
  ),
  valid("numeric-abs", "functions/abs()", "abs(-7px)", 7, px),
  valid("numeric-sign", "functions/sign()", "sign(-2%)", -1),
  valid("numeric-round", "functions/round()", "round(12px, 5px)", 10, px),
  valid(
    "numeric-round-negative-tie",
    "functions/round()",
    "round(-7.5px, 5px)",
    -5,
    px
  ),
  valid("numeric-round-up", "types/rounding-strategy", "round(up, -7px, 5px)", -5, px),
  valid(
    "numeric-round-down",
    "types/rounding-strategy",
    "round(down, -7px, 5px)",
    -10,
    px
  ),
  valid(
    "numeric-round-zero",
    "types/rounding-strategy",
    "round(to-zero, -7px, 5px)",
    -5,
    px
  ),
  valid("numeric-round-default", "functions/round()", "round(3.7)", 4),
  valid("numeric-round-expression", "functions/round()", "round(abs(-3.7), 1)", 4),
  valid("numeric-mod", "functions/mod()", "mod(-7px, 3px)", 2, px),
  valid("numeric-mod-negative-divisor", "functions/mod()", "mod(7px, -3px)", -2, px),
  valid("numeric-rem", "functions/rem()", "rem(-7px, 3px)", -1, px),
  valid("numeric-sin", "functions/sin()", "sin(90deg)", 1),
  valid("numeric-cos", "functions/cos()", "cos(0)", 1),
  valid("numeric-tan", "functions/tan()", "tan(45deg)", 1),
  valid("numeric-asin", "functions/asin()", "asin(.5)", 30, deg),
  valid("numeric-acos", "functions/acos()", "acos(0)", 90, deg),
  valid("numeric-atan", "functions/atan()", "atan(1)", 45, deg),
  valid("numeric-atan2", "functions/atan2()", "atan2(10px, -10px)", 135, deg),
  valid("numeric-pow", "functions/pow()", "pow(3, 4)", 81),
  valid("numeric-sqrt", "functions/sqrt()", "sqrt(81)", 9),
  valid("numeric-hypot", "functions/hypot()", "hypot(3px, 4px)", 5, px),
  valid("numeric-log", "functions/log()", "log(8, 2)", 3),
  valid("numeric-exp", "functions/exp()", "exp(0)", 1),
  valid("numeric-progress", "functions/progress()", "progress(20px, 10px, 30px)", 0.5),
  valid(
    "numeric-nested",
    "functions/calc()",
    "calc(hypot(3px, 4px) + abs(-2px))",
    7,
    px
  ),
  valid("numeric-unit-cancellation", "types/calc-product", "calc(1in / 24px)", 4),
  invalid("numeric-reject-dimension-product", "calc(2px * 3px)"),
  invalid("numeric-reject-mixed-sum", "calc(10px + 2%)"),
  invalid("numeric-reject-incompatible-min", "min(10px, 2s)"),
  invalid("numeric-reject-unspaced-sum", "calc(10px+2px)"),
  invalid("numeric-reject-divide-zero", "calc(4px / 0)"),
  invalid("numeric-reject-sqrt-domain", "sqrt(-1)"),
  invalid("numeric-reject-hex-number", "0x10px"),
  invalid("numeric-reject-trailing", "abs(-7px)junk"),
  invalid("numeric-reject-open-function", "calc(2px + 3px"),
  invalid("numeric-reject-unsupported-unit", "2imaginary"),
  invalid("numeric-reject-unknown-function", "mystery(3px)"),
  invalid("numeric-reject-top-level-expression", "2px + 3px"),
  invalid("numeric-reject-empty-function", "min()"),
  invalid("numeric-reject-unary-function", "-abs(2px)"),
  invalid("numeric-reject-unary-group", "calc(-(2px))"),
  invalid("numeric-reject-bare-group", "(2px)"),
  invalid("numeric-reject-bare-constant", "pi"),
  invalid(
    "numeric-reject-deep-expression",
    "calc(".repeat(100) + "1px" + ")".repeat(100)
  ),
  invalid("numeric-reject-round-zero", "round(2px, 0px)"),
  invalid("numeric-reject-trigonometric-length", "sin(2px)")
];

// These run through the production declaration/cascade path, then inspect the
// computed width consumed by layout. The parser-only cases above also cover
// angle, time, frequency and resolution dimensions.
export const styleCases = [
  [
    "math-width-absolute",
    "functions/abs()",
    "width:abs(-27px)",
    { width: 27, width_mode: 1 }
  ],
  [
    "math-width-round",
    "functions/round()",
    "width:round(up, 27px, 10px)",
    { width: 30, width_mode: 1 }
  ],
  [
    "math-width-mod",
    "functions/mod()",
    "width:mod(-7px, 3px)",
    { width: 2, width_mode: 1 }
  ],
  [
    "math-width-remainder",
    "functions/rem()",
    "width:rem(7px, 3px)",
    { width: 1, width_mode: 1 }
  ],
  [
    "math-width-hypot",
    "functions/hypot()",
    "width:hypot(30px, 40px)",
    { width: 50, width_mode: 1 }
  ],
  [
    "math-width-sine",
    "functions/sin()",
    "width:calc(sin(90deg) * 40px)",
    { width: 40, width_mode: 1 }
  ],
  [
    "math-width-cosine",
    "functions/cos()",
    "width:calc(cos(0) * 30px)",
    { width: 30, width_mode: 1 }
  ],
  [
    "math-width-tangent",
    "functions/tan()",
    "width:calc(tan(45deg) * 20px)",
    { width: 20, width_mode: 1 }
  ],
  [
    "math-width-power",
    "functions/pow()",
    "width:calc(pow(3, 3) * 1px)",
    { width: 27, width_mode: 1 }
  ],
  [
    "math-width-square-root",
    "functions/sqrt()",
    "width:calc(sqrt(625) * 1px)",
    { width: 25, width_mode: 1 }
  ],
  [
    "math-width-logarithm",
    "functions/log()",
    "width:calc(log(8, 2) * 10px)",
    { width: 30, width_mode: 1 }
  ],
  [
    "math-width-exponential",
    "functions/exp()",
    "width:calc(exp(0) * 24px)",
    { width: 24, width_mode: 1 }
  ],
  [
    "math-width-sign",
    "functions/sign()",
    "width:calc(sign(-20%) * -23px)",
    { width: 23, width_mode: 1 }
  ],
  [
    "math-width-progress",
    "functions/progress()",
    "width:calc(progress(20px, 10px, 30px) * 40px)",
    { width: 20, width_mode: 1 }
  ],
  [
    "math-width-font-context",
    "types/length",
    "font-size:20px;width:abs(-2em)",
    { width: 40, width_mode: 1 }
  ],
  [
    "math-width-percent",
    "types/percentage",
    "width:round(53%, 10%)",
    { width: 50, width_mode: 2 }
  ],
  [
    "math-width-reject-squared-length",
    "types/calc-product",
    "width:17px;width:calc(2px * 3px)",
    { width: 17, width_mode: 1 }
  ],
  [
    "math-width-reject-bare-number",
    "types/calc-value",
    "width:17px;width:pow(2, 3)",
    { width: 17, width_mode: 1 }
  ],
  [
    "math-width-reject-angle",
    "types/angle",
    "width:17px;width:atan(1)",
    { width: 17, width_mode: 1 }
  ],
  [
    "math-width-reject-bare-sum",
    "types/calc-sum",
    "width:17px;width:2px + 3px",
    { width: 17, width_mode: 1 }
  ],
  [
    "math-width-reject-overflow",
    "functions/pow()",
    "width:17px;width:calc(pow(10, 100) * 1px)",
    { width: 17, width_mode: 1 }
  ]
] as const;
