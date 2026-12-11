type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?
];
export const cases: Case[] = [];
const frames =
  "@keyframes pulse{from{opacity:.2;width:20px}50%{opacity:.6;width:40px}to{opacity:1;width:60px}}#target{animation:pulse 2s linear}";
for (const type of [
  "atrules/@keyframes",
  "types/keyframe-block",
  "types/keyframe-selector",
  "types/qualified-rule-list"
]) {
  cases.push([
    "computed-" + type,
    type,
    frames,
    {
      keyframes: [
        [0, 0.2, 20],
        [0.5, 0.6, 40],
        [1, 1, 60]
      ]
    },
    "sheet"
  ]);
}
cases.push([
  "keyframe-selector-list",
  "types/keyframe-selector",
  "@keyframes pulse{from,50%{opacity:.2;width:20px}to{opacity:1;width:60px}}#target{animation:pulse 2s}",
  {
    keyframes: [
      [0, 0.2, 20],
      [0.5, 0.2, 20],
      [1, 1, 60]
    ]
  },
  "sheet"
]);
cases.push([
  "keyframe-duplicate-merge",
  "types/keyframe-block",
  "@keyframes pulse{0%{opacity:.2}0%{width:20px}100%{opacity:1;width:60px}}#target{animation:pulse 2s}",
  {
    keyframes: [
      [0, 0.2, 20],
      [1, 1, 60]
    ]
  },
  "sheet"
]);
cases.push([
  "keyframe-unknown-name",
  "atrules/@keyframes",
  "@keyframes pulse{from{opacity:0}to{opacity:1}}#target{animation:missing 2s}",
  { keyframes: [] },
  "sheet"
]);
cases.push([
  "nested-rule-list",
  "types/rule-list",
  "@media(min-width:500px){@supports(width:1px){#target{width:37px}}#target{height:23px}}",
  { width: 37, height: 23 },
  "sheet"
]);
cases.push([
  "inactive-rule-list",
  "types/rule-list",
  "#target{width:13px}@media(min-width:1500px){#target{width:37px}}",
  { width: 13 },
  "sheet"
]);
cases.push([
  "style-block-contents",
  "types/block-contents",
  "#target{width:37px;height:23px;color:blue}",
  { width: 37, height: 23, color: 255 },
  "sheet"
]);
cases.push([
  "style-block-recovery",
  "types/block-contents",
  "#target{width:37px;invalid; height:23px;color:blue}",
  { width: 37, height: 23, color: 255 },
  "sheet"
]);
cases.push([
  "var-args-value",
  "types/var-args",
  "--measure:37px;width:var(--measure,13px)",
  { width: 37 }
]);
cases.push([
  "var-args-fallback",
  "types/var-args",
  "width:var(--missing,37px)",
  { width: 37 }
]);
cases.push([
  "var-args-nested",
  "types/var-args",
  "width:var(--missing,var(--other,37px))",
  { width: 37 }
]);
cases.push([
  "hsla-function",
  "functions/hsla()",
  "color:hsla(120,100%,50%,1)",
  { color: 0x00ff00 }
]);
cases.push([
  "hsla-modern",
  "functions/hsla()",
  "color:hsla(240 100% 50% / 100%)",
  { color: 255 }
]);
cases.push([
  "hsla-invalid",
  "functions/hsla()",
  "color:red;color:hsla(120,100%,1)",
  { color: 0xff0000 }
]);
cases.push([
  "gradient-angle-percentage",
  "types/angle-percentage",
  "background-image:conic-gradient(red 0deg,red 50%,red 1turn)",
  { gradient: true, gradient_color: 0xffff0000 }
]);
cases.push([
  "gradient-angle-percentage-invalid",
  "types/angle-percentage",
  "background-image:conic-gradient(red 0deg,red 50%,red 1turn);background-image:conic-gradient(red 1px,blue)",
  { gradient: true, gradient_color: 0xffff0000 }
]);
cases.push([
  "zero-radius",
  "types/zero",
  "border-radius:20px;border-radius:0",
  { border_radii: [0, 0, 0, 0, 0, 0, 0, 0] }
]);
cases.push([
  "zero-radius-reject-nonzero",
  "types/zero",
  "border-radius:0;border-radius:3",
  { border_radii: [0, 0, 0, 0, 0, 0, 0, 0] }
]);
cases.push([
  "gradient-image",
  "types/image",
  "background-image:linear-gradient(red,red)",
  { gradient: true, gradient_color: 0xffff0000 }
]);
cases.push([
  "gradient-image-none",
  "types/image",
  "background-image:linear-gradient(red,red);background-image:none",
  { gradient: false, gradient_color: 0 }
]);
