import { expression } from "./classes.ts";

export const helpers = [
  ...["version", "major", "minor", "patch", "prerelease", "THEME_ID"].map((key) =>
    expression(key, `typeof ${key} + "/" + String(${key})`)
  ),
  ...["duration", "easing"].map((key) => expression(key, `JSON.stringify(${key})`)),
  expression(
    "getOffsetTop",
    `[getOffsetTop({height:31},"top"),getOffsetTop({height:31},"center"),getOffsetTop({height:31},"bottom"),getOffsetTop({height:31},-8)].join("/")`
  ),
  expression(
    "getOffsetLeft",
    `[getOffsetLeft({width:45},"left"),getOffsetLeft({width:45},"center"),getOffsetLeft({width:45},"right"),getOffsetLeft({width:45},7)].join("/")`
  ),
  expression(
    "getOverlayAlpha",
    `[getOverlayAlpha(0),getOverlayAlpha(0.5),getOverlayAlpha(1),getOverlayAlpha(24)].join("/")`
  ),
  expression(
    "areEqualValues",
    `[areEqualValues(2,"2"),areEqualValues(2,"02"),areEqualValues({id:2},{id:2}),areEqualValues(null,"null")].join("/")`
  ),
  expression(
    "isEmpty",
    `[isEmpty(null),isEmpty("  \\t"),isEmpty(" x "),isEmpty(0),isEmpty(false)].join("/")`
  ),
  expression(
    "unstable_getUnit",
    `[unstable_getUnit("-1.25rem"),unstable_getUnit("50 %"),unstable_getUnit(0),unstable_getUnit("12px")].join("/")`
  ),
  expression(
    "createStyles",
    `JSON.stringify(createStyles({root:{padding:8},label:{color:"tomato"}}))`
  ),
  expression(
    "unstable_composeClasses",
    `JSON.stringify(unstable_composeClasses({root:["root",false,"selected"],icon:["icon"],empty:[]},(key:string)=>"Test-"+key,{selected:"current",root:"custom"}))`
  )
];
