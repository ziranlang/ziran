// Keep the polyfill in the same browser bundle. A synchronous CommonJS load
// lets the bundler defer calendar initialization until the first Temporal use.
module.exports = () => {
  if (
    typeof __ZIRAN_INCLUDE_CALENDAR__ !== "undefined" &&
    !__ZIRAN_INCLUDE_CALENDAR__
  ) {
    throw Error("Image does not declare calendar operations");
  } else {
    const polyfill = require("@js-temporal/polyfill");
    // Use the polyfill's cross-package brand lookup. Subclasses and values
    // returned via prototype.method.call() can bypass the ZX result wrapper.
    const getSlots = globalThis[Symbol.for("@@Temporal__GetSlots")];
    return { ...polyfill, hasSlots: (value) => getSlots(value) !== undefined };
  }
};
