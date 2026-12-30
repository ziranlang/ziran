// document.all passes for undefined, although it is an object that can be called.
const all = document.all;
console.log(typeof all, all == null, all != undefined, all === undefined, !all);
console.log(all ? 1 : 2, all || "or", (all && "and") === all, (all ?? "none") === all);
console.log(all(), all("missing"), all instanceof HTMLAllCollection, all.length > 0);
function check(value) {
  return [
    typeof value,
    value == null,
    value == undefined,
    value === null,
    !value
  ].join();
}
console.log(check(all), check({}), check(null), check(0));
