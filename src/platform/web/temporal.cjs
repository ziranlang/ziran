// Keep the polyfill in the same browser bundle. A synchronous CommonJS load
// lets the bundler defer calendar initialization until the first Temporal use.
module.exports = () => {
  if (typeof __ZIRAN_INCLUDE_CALENDAR__ !== "undefined" && !__ZIRAN_INCLUDE_CALENDAR__) {
    throw Error("Image does not declare calendar operations");
  } else {
    return require("@js-temporal/polyfill");
  }
};
