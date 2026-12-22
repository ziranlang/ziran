import { print } from "ziran";

// Long texts around the sizes at which a writer or reader changes blocks, each with
// every kind of character behind it, then many names and hooks on Object.prototype.
const fills = ["a", "ü", "\t"];
const ends = ["x", "\n", "é", "日", "😀", "\ud800", "\udc00", "\0", "\ufffd", "\uffef"];

export function main() {
  let bad = 0;
  ends.forEach((end, i) => {
    for (const size of [1, 3, 1023, 2047, 2048, 2049, 16380]) {
      const fill = fills[(i + size) % 3];
      const text = fill.repeat(size) + end + fill.repeat(3) + end;
      const written = JSON.stringify([1.5, text]);
      const read = JSON.parse(written);
      if (read[1] !== text) {
        print("bad " + i + " " + size + " " + fill.charCodeAt(0));
        bad++;
      }
      print(size + " " + written.length);
    }
  });
  const names = {};
  for (let i = 0; i < 200; i++) {
    names["name" + i * 7919 + "é".repeat(i % 3)] = i;
  }
  const many = JSON.stringify([names, names]);
  print(JSON.stringify(JSON.parse(many)) === many);
  const failing = {
    get a() {
      throw new Error("stop");
    }
  };
  try {
    JSON.stringify([1, failing]);
  } catch (error) {
    print(error.message);
  }
  print(JSON.stringify([1, { a: 2 }]));
  Object.defineProperty(Object.prototype, "hooked", {
    set() {
      bad++;
    },
    configurable: true
  });
  print(JSON.stringify(JSON.parse('[{"hooked":1,"id":2},{"hooked":3}]')));
  delete Object.prototype.hooked;
  print(JSON.stringify(JSON.parse('[{"hooked":1,"id":2}]')));
  print("bad " + bad);
}
