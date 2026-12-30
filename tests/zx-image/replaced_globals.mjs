const read = () => [new Map().tag, new Date().tag, Math.max(), JSON.stringify(0)];
const original = [Map, Date, Math, JSON];
globalThis.Map = class {
  tag = "map";
};
globalThis.Date = class {
  tag = "date";
};
globalThis.Math = { max: () => 12 };
globalThis["JSON"] = { stringify: () => "json" };
console.log(read().join(","));
console.log(
  Map === globalThis.Map,
  Date === globalThis.Date,
  Math === globalThis.Math,
  JSON === globalThis.JSON
);
globalThis.Map = original[0];
globalThis.Date = original[1];
globalThis.Math = original[2];
globalThis.JSON = original[3];
console.log(new Map().size, new Date(0).getTime(), Math.max(2, 3), JSON.stringify(1));
