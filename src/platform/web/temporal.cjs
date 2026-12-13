// Keep the polyfill in the same browser bundle. A synchronous CommonJS load
// lets the bundler defer calendar initialization until the first Temporal use.
module.exports = () => require("@js-temporal/polyfill");
