console.group("one %s", 1);
console.log("a\nb");
console.groupCollapsed();
console.info({ x: 1 });
console.groupEnd();
console.warn("w");
console.groupEnd();
console.groupEnd();
console.log("out");
console.count();
console.count("x");
console.count();
console.countReset();
console.count();
console.countReset("no");
console.assert(true, "no");
console.assert(false, "yes %d", 4);
console.assert(false);
console.assert(0, { a: 1 }, 2);
console.dir({ a: { b: { c: { d: 1 } } } }, { depth: 0 });
console.dir({ a: { b: { c: { d: 1 } } } }, { depth: null });
console.dir("text");
console.dirxml("a", 1);
console.dir([1, 2], { showHidden: true });
console.table([
  { a: 1, b: "x" },
  { a: 2, c: true }
]);
console.table([
  [1, 2],
  [3, 4, 5]
]);
console.table(["p", "q"]);
console.table({ r: { v: 1 }, s: 3 });
console.table([{ a: 1, b: 2 }], ["b"]);
console.table(
  new Map([
    ["k", { z: 1 }],
    ["m", 2]
  ])
);
console.table(new Set([1, "two"]));
console.table(5);
console.table([]);
console.table([{ o: { p: 1, q: 2, r: 3 }, l: [1, 2, 3, 4], n: null, u: undefined }]);
console.table([{ a: 1 }], ["zz"]);
console.group("t");
console.table([{ a: 1 }]);
console.groupEnd();
