type Case = {
  id: string;
  feature: string;
  text: string;
  sizes?: number[];
  available?: number;
  gap?: number;
  min?: number[];
  max?: number[];
};
export const cases: Case[] = [];

function size(
  id: string,
  feature: string,
  text: string,
  sizes: number[],
  options: Partial<Case> = {}
) {
  cases.push({ id: "grid-" + id, feature, text, sizes, ...options });
}

size("fraction", "types/flex", "1fr 2fr", [100, 200]);
size("fraction-small", "types/track-breadth", ".25fr .25fr", [75, 75]);
size("fixed", "types/fixed-breadth", "20px 30px", [20, 30]);
size("percent", "types/track-size", "25% 1fr", [75, 215], { gap: 10 });
size("list", "types/track-list", "20px 1fr 2fr", [20, 90, 180], { gap: 5 });
size("explicit-list", "types/explicit-track-list", "20px 1fr", [20, 280]);
size(
  "minmax",
  "functions/minmax() for grid-template-columns,grid-template-rows",
  "minmax(20px,1fr) 2fr",
  [100, 200]
);
size("minimum-freeze", "types/inflexible-breadth", "minmax(200px,1fr) 1fr", [200, 100]);
size("max-less-than-min", "types/fixed-size", "minmax(50px,20px) 1fr", [50, 250]);
size("fixed-max-growth", "types/fixed-size", "minmax(20px,100px) 1fr", [100, 200]);
size(
  "fixed-max-distribution",
  "types/fixed-size",
  "minmax(20px,100px) minmax(20px,100px)",
  [50, 50],
  { available: 100 }
);
size(
  "repeat",
  "functions/repeat() for <auto-repeat>,<fixed-repeat>,<track-repeat>",
  "repeat(3,1fr)",
  [100, 100, 100]
);
size("track-repeat", "types/track-repeat", "repeat(2,20px 1fr)", [20, 130, 20, 130]);
size("fixed-repeat", "types/fixed-repeat", "repeat(2,minmax(10px,30px))", [30, 30]);
size(
  "repeat-after-track",
  "types/track-list",
  "10px repeat(2,1fr) 10px",
  [10, 140, 140, 10]
);
size(
  "fit-content",
  "functions/fit-content() for grid-template-columns,grid-template-rows",
  "fit-content(30px)",
  [30],
  { min: [10], max: [50] }
);
size("fit-minimum", "types/track-size", "fit-content(5px)", [10], {
  min: [10],
  max: [50]
});
size("fit-percentage", "types/track-size", "fit-content(10%)", [30], {
  min: [10],
  max: [50]
});
size("auto", "types/track-breadth", "auto auto", [155, 145], {
  min: [20, 10],
  max: [40, 30]
});
size("content-sizes", "types/inflexible-breadth", "min-content max-content", [20, 90], {
  min: [20, 30],
  max: [70, 90]
});
size("math", "types/fixed-breadth", "calc(2 * 10px) 1fr", [20, 280]);
size("relative-length", "types/fixed-breadth", "2em 1fr", [32, 268]);
size("escaped", "types/track-size", String.raw`m\69 nmax(10px,1fr) 1fr`, [150, 150]);
size("comments", "types/track-list", "20px/**/1fr", [20, 280]);
size("none", "types/track-list", "none", []);
size("zero-fraction", "types/flex", "0fr 1fr", [0, 300]);
size("indefinite-fractions", "types/flex", "1fr 2fr", [40, 80], {
  available: -1,
  min: [10, 20],
  max: [30, 80]
});
for (const [index, text] of [
  "",
  "1",
  "-1px",
  "-1fr",
  "1deg",
  "1s",
  "1fr garbage",
  "1px,2px",
  "minmax(1fr,10px)",
  "minmax(10px)",
  "minmax(10px,20px,30px)",
  "minmax(-1px,20px)",
  "fit-content(1fr)",
  "fit-content(auto)",
  "repeat(0,1fr)",
  "repeat(-1,1fr)",
  "repeat(1.5,1fr)",
  "repeat(2,)",
  "repeat(2,repeat(2,1fr))",
  "repeat(65,1px)",
  "repeat(64,1px) 1px",
  "repeat(1e300,1fr)",
  "minmax(10px,20px",
  "1e300fr",
  "none 1fr",
  "subgrid",
  "masonry",
  "repeat(auto-fill,10px)",
  "[named] 1fr"
].entries()) {
  cases.push({ id: "grid-invalid-" + index, feature: "types/track-list", text });
}
