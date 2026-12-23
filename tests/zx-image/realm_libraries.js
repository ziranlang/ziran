// A new realm has its own Date, RegExp, Promise and other libraries.
const realm = new ShadowRealm();
realm.evaluate(
  "for (const owner of [Date.prototype, RegExp.prototype, Promise.prototype, JSON, Reflect, Map.prototype, Iterator.prototype, Math, Intl, Temporal]) owner.mark = 1; 0"
);
console.log(
  [
    Date.prototype,
    RegExp.prototype,
    Promise.prototype,
    JSON,
    Reflect,
    Map.prototype,
    Iterator.prototype,
    Math,
    Intl,
    Temporal
  ]
    .map((owner) => owner.mark)
    .join()
);
// The same objects are there at each later call.
console.log(realm.evaluate("[Date.prototype.mark, JSON.mark, Intl.mark].join()"));
console.log(realm.evaluate("[1, 2].values().map((x) => x + 1).toArray().join()"));
console.log(realm.evaluate("(function* () { yield 4; })().take(1).toArray().join()"));
console.log(realm.evaluate("new Date(0).toISOString() + 'xab'.replace(/a(b)/, '-$1')"));
console.log(
  realm.evaluate("new Date(0) instanceof globalThis.Date && globalThis.JSON === JSON")
);
console.log(
  realm.evaluate(
    "['Date', 'RegExp', 'Promise', 'Iterator', 'Proxy', 'parseInt', 'NaN', 'eval'].filter((name) => !Object.hasOwn(globalThis, name)).length"
  )
);

// Two realms do not share theirs either.
const other = new ShadowRealm();
console.log(other.evaluate("typeof Date.prototype.mark"));

// What a realm starts later goes on in that realm.
const later = realm.evaluate(
  "(report) => { (async () => { await null; const list = await Promise.all([1, Promise.resolve(2)]); report([list.join(), Promise.prototype.mark, new Date(0).mark].join()); })(); }"
);
later((text) => console.log("later", text, Promise.prototype.mark));
other.evaluate(
  "(report) => { Promise.resolve(5).then((x) => report(x + ' ' + typeof Promise.prototype.mark)); }"
)((text) => console.log("other", text));
Promise.resolve("main").then((text) =>
  console.log(text, typeof Promise.prototype.mark)
);

// A call that throws comes back to the realm that made it.
try {
  realm.evaluate("null.x");
} catch (error) {
  console.log(error instanceof TypeError, Date.prototype.mark);
}
console.log(realm.evaluate("(call) => call()")(() => typeof Date.prototype.mark));
