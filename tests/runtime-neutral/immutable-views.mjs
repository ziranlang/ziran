import assert from "node:assert/strict";
import {
  immutableBufferMethods,
  immutableIndex
} from "../../src/platform/web/views.ts";

const proxies = new WeakSet();
const frozen = immutableBufferMethods.transferToImmutable.call(new ArrayBuffer(8));
const view = new Uint8Array(frozen);
const child = Object.create(view);
for (const owner of [view, child, view.subarray(1), Object.create(child)]) {
  assert.equal(immutableIndex(owner, "0", proxies), true);
  assert.equal(immutableIndex(owner, "00", proxies), false);
}
assert.equal(immutableIndex(new Uint8Array(1), 0, proxies), false);
assert.equal(immutableIndex(new DataView(frozen), 0, proxies), false);
Object.defineProperty(child, "0", {
  get() {
    throw Error("read accessor");
  }
});
assert.equal(immutableIndex(Object.create(child), 0, proxies), false);
const proxy = new Proxy(view, {
  getPrototypeOf() {
    throw Error("observed parent");
  },
  getOwnPropertyDescriptor() {
    throw Error("observed descriptor");
  }
});
proxies.add(proxy);
assert.equal(immutableIndex(Object.create(proxy), 0, proxies), false);
console.log("PASS immutable view, inherited index, shadow and proxy boundaries");
