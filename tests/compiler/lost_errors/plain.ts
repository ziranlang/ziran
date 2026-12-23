function inner(): never { throw new RangeError("lost"); }
async function f() { await null; inner(); }
f(); setTimeout(() => console.log("later"), 20);
