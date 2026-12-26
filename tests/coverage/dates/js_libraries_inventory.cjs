// Inventory the pinned public root exports and class members without invoking getters.
const { createRequire } = require("node:module");
const load = createRequire(process.cwd() + "/package.json");
const result = {};
function members(obj, prefix, target) {
  for (const name of Object.getOwnPropertyNames(obj)) {
    if (
      name === "constructor" ||
      (typeof obj === "function" &&
        ["prototype", "length", "name", "caller", "arguments"].includes(name)) ||
      /^[#$ _]/.test(name)
    )
      continue;
    target.push(prefix + name);
  }
}
for (const name of ["date-fns", "dayjs", "luxon"]) {
  const api = load(name);
  const names = [];
  if (name === "dayjs") {
    names.push("default");
    members(api, "", names);
    members(api.prototype, "Dayjs.", names);
  } else {
    names.push(...Object.keys(api));
    if (name === "luxon") {
      for (const [key, value] of Object.entries(api)) {
        if (typeof value === "function") {
          members(value, key + ".", names);
          if (value.prototype) members(value.prototype, key + ".prototype.", names);
        }
      }
    }
  }
  result[name] = {
    version: load("./node_modules/" + name + "/package.json").version,
    members: names.sort()
  };
}
console.log(JSON.stringify(result));
