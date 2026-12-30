// A strict function that calls itself in tail position uses no stack. Node keeps a frame
// for each call, so the first cases overflow there.
const sum = (n, total = 0) => (n === 0 ? total : sum(n - 1, total + n));
console.log(sum(300000));
function even(n) {
  "use strict";
  return n === 0 || (n !== 1 && even(n - 2));
}
console.log(even(200000), even(200001));
const made = [];
(function each(n, extra) {
  var kept;
  if (n === 3) return;
  let own = n * 2;
  made.push(() => [n, own, extra, kept]);
  kept = n;
  return each(n + 1);
})(0, "x");
console.log(made.map((f) => f().join()).join(" "));
function swap(a, b, n) {
  return n ? swap(b, a, n - 1) : [a, b];
}
console.log(swap(1, 2, 3).join(), ((n) => n)(1));
let other = function g(n) {
  return n ? other(n - 1) : "end";
};
const first = other;
other = (n) => "other " + n;
console.log(first(3));
const nn = (n) => (n ? null : 5) ?? nn(n - 1);
console.log(nn(200000));
function old(n) {
  return n ? old(n - 1) : "old";
}
eval("var x = 1; old = (n) => 'new ' + n");
console.log(old(2));
let log = [];
function g(n) {
  if (n === 1) h();
  return n ? g(n - 1) : "g";
}
function h() {
  g = (n) => "replaced";
}
console.log(g(2));
const k = (n) => {
  try {
    return n ? k(n - 1) : "k";
  } finally {
    log.push(n);
  }
};
console.log(k(3), log.join());
const w = (n, list) => {
  for (const item of list) {
    if (n) return w(n - 1, list);
  }
  return n;
};
console.log(w(50, [1]));
