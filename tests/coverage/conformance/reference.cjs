// The pinned reference engine uses this bundle only for declared Test262
// features selected by the adapter before the test is executed.
require("core-js/configurator")({
  usePolyfill: [
    "Iterator.prototype.chunks",
    "Iterator.prototype.includes",
    "Math.sumPrecise"
  ]
});
require("core-js/modules/es.iterator.chunks");
require("core-js/modules/es.iterator.includes");
require("core-js/modules/es.math.sum-precise");
