// Computed imports find the scripts that the program names, and a module finds itself.
export default 42;
const paths = () => ({ other: "./computed_imports/other.js" });
const text = {
  toString() {
    return "./computed_imports/other.js";
  }
};
const show = async (name, request) => {
  try {
    console.log(name, (await request).default);
  } catch (error) {
    console.log(name, "refused");
  }
};
await show("literal", import("./computed_imports/other.js"));
await show("call", import(paths().other));
await show("choice", import(paths ? "./computed_imports/other.js" : "./missing.js"));
await show("missing", import(paths ? "./missing.js" : "./computed_imports/other.js"));
await show("object", import(text));
import("./computed_imports.mjs").then((self) => console.log("self", self.default));
