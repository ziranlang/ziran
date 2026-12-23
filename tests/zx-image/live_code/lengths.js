// The length of a numeric array, read many times first and then after everything a
// program can do to it. The lines wait until the end, because Node prints with such arrays.
const lines = [];
const note = (...words) => lines.push(words.join(" "));
const kinds = [
  Int8Array,
  Uint8Array,
  Uint8ClampedArray,
  Int16Array,
  Uint16Array,
  Int32Array,
  Uint32Array,
  Float32Array,
  Float64Array
];
function total(view) {
  let sum = 0;
  for (let i = 0; i < 400; i++) sum += view.length;
  return sum;
}
const shared = Object.getPrototypeOf(Uint8Array.prototype);
const getter = Object.getOwnPropertyDescriptor(shared, "length");
const views = kinds.map((kind, i) => new kind(i + 1));
const show = (what) => note(what, views.map(total).join());
show("plain");
note(
  "empty",
  total(new Uint8Array(0)),
  "part",
  total(new Uint8Array(new ArrayBuffer(16), 4, 5))
);

const own = new Uint8Array(3);
total(own);
Object.defineProperty(own, "length", { value: 7 });
note("own field", total(own), total(new Uint8Array(3)));

const other = new Uint8Array(3);
other.name = "x";
note("another own field", total(other), other.name);

class Named extends Uint8Array {
  get length() {
    return 11;
  }
}
class Plain extends Uint8Array {}
note("classes", total(new Named(2)), total(new Plain(2)));

const moved = new Uint8Array(3);
total(moved);
Object.setPrototypeOf(moved, { length: 13 });
note("own parent", total(moved));
Object.setPrototypeOf(moved, null);
note("no parent", moved.length);
Object.setPrototypeOf(moved, Uint8Array.prototype);
note("parent again", total(moved));

const gone = new Uint8Array(6);
total(gone);
structuredClone(gone.buffer, { transfer: [gone.buffer] });
note("memory given away", total(gone));

const buffer = new ArrayBuffer(4, { maxByteLength: 16 });
const tracking = new Uint8Array(buffer),
  fixed = new Uint8Array(buffer, 0, 4);
note("before resize", total(tracking), total(fixed));
buffer.resize(12);
note("after resize", total(tracking), total(fixed));
buffer.resize(2);
note("too small", total(tracking), total(fixed));

Object.defineProperty(Uint8Array.prototype, "length", {
  value: 17,
  configurable: true
});
show("one kind changed");
delete Uint8Array.prototype.length;
show("one kind restored");
Object.setPrototypeOf(Int16Array.prototype, { length: 19 });
show("parent of one kind");
Object.setPrototypeOf(Int16Array.prototype, shared);
show("parent restored");
Object.defineProperty(shared, "length", {
  get() {
    return 23;
  },
  configurable: true
});
show("all kinds changed");
Object.defineProperty(shared, "length", { value: 29, configurable: true });
show("all kinds a value");
delete shared.length;
note("removed", views.map((view) => view.length).join());
Object.defineProperty(shared, "length", getter);
show("all restored");
Object.defineProperty(shared, "length", {
  get: Object.getOwnPropertyDescriptor(shared, "byteLength").get,
  configurable: true
});
show("another getter of the engine");
Object.defineProperty(shared, "length", getter);

function until(view, change) {
  let count = 0;
  for (let i = 0; i < view.length; i++) {
    count++;
    if (i === 500) change(view);
  }
  return count;
}
note(
  "changed in a loop",
  until(new Uint8Array(1000), (view) =>
    Object.defineProperty(view, "length", { value: 700 })
  )
);
note(
  "parent changed in a loop",
  until(new Uint8Array(1000), () =>
    Object.defineProperty(shared, "length", {
      get() {
        return 600;
      },
      configurable: true
    })
  )
);
Object.defineProperty(shared, "length", getter);
note(
  "given away in a loop",
  until(new Uint8Array(1000), (view) =>
    structuredClone(view.buffer, { transfer: [view.buffer] })
  )
);
show("end");
console.log(lines.join("\n"));
