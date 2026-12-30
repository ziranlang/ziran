import { early } from "../module_objects.mjs";
export { early as passed } from "../module_objects.mjs";
export const late = early();
export const name = (() => {
  try {
    return passed;
  } catch (error) {
    return error.name;
  }
})();
