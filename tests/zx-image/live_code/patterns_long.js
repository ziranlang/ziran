// Each match takes more than a hundred megabytes while it lasts. All of them together
// would not fit into the memory of a page.
const text = "é€".repeat(500000);
const patterns = [..."bcdefghijklmnopqrstuvwxyz"].map(
  (c) => new RegExp(`^(?:a|[^${c}])+$`, "u")
);
console.log(patterns.map((pattern) => pattern.test(text)).join(" "));
console.log(text.match(patterns[2])[0].length, text.replace(patterns[4], "x"));
