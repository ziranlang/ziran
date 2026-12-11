type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet")?
];
export const cases: Case[] = [];
const image =
  "background-image:linear-gradient(red,red);background-color:blue;background-size:20px 20px;";
const props: [string, string, Record<string, unknown>][] = [
  ["background-position", "right 10px bottom 15px", { bg_offset: [70, 45] }],
  ["background-position-x", "right 10px", { bg_offset: [70, 0] }],
  ["background-position-y", "bottom 15px", { bg_offset: [0, 45] }],
  ["background-position-inline", "end 10px", { bg_offset: [70, 0] }],
  ["background-position-block", "end 15px", { bg_offset: [0, 45] }],
  ["background-repeat", "no-repeat space", { bg_repeat: [1, 3] }],
  ["background-repeat-x", "round", { bg_repeat: [2, 0] }],
  ["background-repeat-y", "space", { bg_repeat: [0, 3] }],
  ["background-repeat-inline", "no-repeat", { bg_repeat: [1, 0] }],
  ["background-repeat-block", "no-repeat", { bg_repeat: [0, 1] }],
  ["background-size", "50% 25%", { bg_size: [50, 20] }],
  ["background-origin", "content-box", { bg_origin: [10, 10], bg_area: [80, 60] }],
  ["background-clip", "content-box", { bg_clip: [10, 10, 10, 10] }],
  ["background-attachment", "scroll", { bg_size: [20, 20] }]
];
for (const [p, v, want] of props) {
  const css = image + "padding:10px;" + p + ":" + v;
  cases.push([p, "properties/" + p, css, want]);
  cases.push([p + "-rollback", "properties/" + p, css + ";" + p + ":mystery", want]);
  cases.push([
    p + "-reset",
    "properties/" + p,
    css + ";" + p + ":initial",
    p.includes("repeat")
      ? { bg_repeat: [0, 0] }
      : p.includes("position")
        ? { bg_offset: [0, 0] }
        : p === "background-size"
          ? { bg_size: [100, 80] }
          : p === "background-origin"
            ? { bg_origin: [0, 0] }
            : p === "background-clip"
              ? { bg_clip: [0, 0, 0, 0] }
              : { bg_size: [20, 20] }
  ]);
}
const red = 0xffff0000,
  blue = 0xff0000ff;
cases.push([
  "background-no-repeat-paint",
  "properties/background-repeat",
  image + "background-repeat:no-repeat",
  { border_pixels: [red, blue, red, blue, blue, blue, blue, blue] }
]);
cases.push([
  "background-position-paint",
  "properties/background-position",
  image + "background-repeat:no-repeat;background-position:40px 30px",
  { border_pixels: [blue, blue, blue, blue, blue, blue, blue, red] }
]);
cases.push([
  "background-clipped-paint",
  "properties/background-clip",
  "background:blue;padding:10px;background-clip:content-box",
  { border_pixels: [0, 0, 0, 0, 0, 0, 0, blue] }
]);
cases.push([
  "background-space-paint",
  "properties/background-repeat",
  image + "background-size:30px 30px;background-repeat:space",
  { bg_size: [30, 30], border_pixels: [red, red, red, red, red, red, blue, blue] }
]);
cases.push([
  "background-round-size",
  "properties/background-repeat",
  image + "background-size:23px 20px;background-repeat:round",
  { bg_size: [25, 20], bg_repeat: [2, 2] }
]);
const layer =
  "linear-gradient(red,red) right 10px bottom 15px / 20px 20px no-repeat scroll content-box padding-box";
cases.push([
  "background-full-shorthand",
  "properties/background",
  "padding:10px;background:" + layer + " blue",
  {
    bg_origin: [10, 10],
    bg_area: [80, 60],
    bg_size: [20, 20],
    bg_offset: [50, 25],
    bg_clip: [0, 0, 0, 0],
    bg_repeat: [1, 1],
    bg: 0x0000ff
  }
]);
for (const [type, css, want] of [
  [
    "bg-clip",
    "background:blue;padding:10px;background-clip:content-box",
    { bg_clip: [10, 10, 10, 10], border_pixels: [0, 0, 0, 0, 0, 0, 0, blue] }
  ],
  [
    "visual-box",
    "background:blue;padding:10px;background-origin:content-box",
    { bg_origin: [10, 10], bg_area: [80, 60] }
  ],
  [
    "bg-position",
    image + "background-position:right 10px bottom 15px",
    { bg_offset: [70, 45] }
  ],
  ["bg-size", image + "background-size:50% auto", { bg_size: [50, 80] }],
  ["repetition", image + "background-repeat:round", { bg_repeat: [2, 2] }],
  ["repeat-style", image + "background-repeat:repeat-x", { bg_repeat: [0, 1] }],
  ["attachment", image + "background-attachment:scroll", { bg_size: [20, 20] }],
  [
    "bg-layer",
    "padding:10px;background:" + layer,
    { bg_offset: [50, 25], bg_size: [20, 20], bg_repeat: [1, 1] }
  ],
  [
    "final-bg-layer",
    "padding:10px;background:" + layer + " blue",
    { bg_offset: [50, 25], bg: 0x0000ff }
  ]
] as [string, string, Record<string, unknown>][]) {
  cases.push(["background-grammar-" + type, "types/" + type, css, want]);
}
for (const value of ["cover", "contain", "auto"]) {
  cases.push([
    "background-size-" + value,
    "properties/background-size",
    image + "background-size:" + value,
    { bg_size: [100, 80] }
  ]);
}
for (const bad of [
  "linear-gradient(red,blue),linear-gradient(blue,red)",
  "red blue",
  "left / -2px",
  "red fixed",
  "left / 2px / 3px",
  "red padding-box padding-box padding-box"
]) {
  cases.push([
    "background-invalid-" + bad,
    "properties/background",
    image + "background:" + bad,
    { bg: 255, bg_size: [20, 20], gradient: true }
  ]);
}
cases.push([
  "background-reset-shorthand",
  "properties/background",
  image + "background-position:30px;background:green",
  { bg_size: [100, 80], bg_offset: [0, 0], bg: 0x008000, gradient: false }
]);
cases.push([
  "background-logical-rtl",
  "properties/background-position-inline",
  image + "direction:rtl;background-position-inline:start 10px",
  { bg_offset: [70, 0] }
]);
cases.push([
  "background-logical-vertical",
  "properties/background-position-block",
  image + "writing-mode:vertical-rl;background-position-block:start 10px",
  { bg_offset: [70, 0] }
]);
cases.push([
  "background-inherit",
  "properties/background-size",
  "main{background-size:25px 30px}#target{background-size:inherit}",
  { bg_size: [25, 30] },
  "sheet"
]);

cases.push([
  "background-adjacent-slash",
  "properties/background",
  "background:linear-gradient(red,red) 40px 30px/20px 20px no-repeat blue",
  {
    bg_size: [20, 20],
    bg_offset: [40, 30],
    border_pixels: [blue, blue, blue, blue, blue, blue, blue, red]
  }
]);
