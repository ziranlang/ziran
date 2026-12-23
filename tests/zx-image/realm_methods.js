import { createRealm } from "ziran";

// A new realm has the methods of every plain value.
const realm = new ShadowRealm();
console.log(
  realm.evaluate("({}).toString()"),
  realm.evaluate("[1].hasOwnProperty(0)"),
  realm.evaluate('Symbol("a").toString()'),
  realm.evaluate("true.toString()"),
  realm.evaluate("10n.toString()"),
  realm.evaluate("(function (a) { return a; }).call(null, 3)"),
  realm.evaluate("(function f() {}).bind().name"),
  realm.evaluate("Object.prototype.toString.call([])"),
  realm.evaluate("new Map([[1, 2]]).get(1)")
);

// An array with the Array of another realm gives arrays of this one, a subclass its own.
const list = [1, 2];
list.constructor = createRealm().Array;
class Kept extends Array {}
console.log(
  Object.getPrototypeOf(list.map((x) => x)) === Array.prototype,
  Object.getPrototypeOf(list.concat([3])) === Array.prototype,
  new Kept(1, 2).filter(() => true) instanceof Kept
);
