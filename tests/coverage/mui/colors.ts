import { expression } from "./classes.ts";

export const colors = [
  expression("colors", `JSON.stringify(colors)`),
  expression(
    "unstable_toUnitless",
    `[unstable_toUnitless("-2.75rem"),unstable_toUnitless(" 50%"),unstable_toUnitless("0.125em")].join("/")`
  ),
  expression(
    "hexToRgb",
    `[hexToRgb("#abc"),hexToRgb("#f008"),hexToRgb("#09Aa3380")].join("/")`
  ),
  expression(
    "rgbToHex",
    `[rgbToHex("rgb(15, 0, 255)"),rgbToHex("rgba(17, 51, 0, 0.5)"),rgbToHex("#fff")].join("/")`
  ),
  expression(
    "decomposeColor",
    `JSON.stringify([decomposeColor("#abcd"),decomposeColor("hsl(10, 25%, 60%)"),decomposeColor("color(display-p3 0.4 0 1 / 0.5)")])`
  ),
  expression(
    "recomposeColor",
    `[recomposeColor({type:"rgba",values:[2.9,8,6,0.5]}),recomposeColor({type:"hsl",values:[42,60,25]}),recomposeColor({type:"color",colorSpace:"srgb",values:[1,0,0,0.2]})].join("/")`
  ),
  expression(
    "hslToRgb",
    `[hslToRgb("hsl(120, 100%, 50%)"),hslToRgb("hsla(240, 50%, 40%, 0.75)")].join("/")`
  ),
  expression(
    "getLuminance",
    `[getLuminance("#888"),getLuminance("hsl(0, 100%, 50%)"),getLuminance("color(srgb 0 1 0)")].join("/")`
  ),
  expression(
    "getContrastRatio",
    `[getContrastRatio("#fff","#000"),getContrastRatio("#222","#222"),Math.round(getContrastRatio("#fff","#1976d2")*1000)].join("/")`
  ),
  expression(
    "alpha",
    `[alpha("#abc",0.25),alpha("rgba(20, 30, 40, 0.8)",2),alpha("hsl(20, 50%, 30%)",-1)].join("/")`
  ),
  ...["lighten", "darken"].map((name) =>
    expression(
      name,
      `[${name}("#123456",0.25),${name}("hsl(90, 70%, 40%)",0.5),${name}("color(display-p3 0 0.5 1)",0.5)].join("/")`
    )
  ),
  expression("emphasize", `[emphasize("#fff"),emphasize("#111",0.5)].join("/")`)
];
