import { print } from "ziran";

const records = [];
for (let i = 0; i < 200; i++) {
  records.push({ id: "n" + i, done: i % 2 === 0, at: i });
}
const samples = {
  text: "x".repeat(20000),
  escapes: 'line\n"two" '.repeat(1000),
  fractions: Array.from({ length: 500 }, (_, i) => (i * 7919 - 1000) / 777),
  records
};
const encoded = Object.fromEntries(
  Object.entries(samples).map(([name, value]) => [name, JSON.stringify(value)])
);

// The runner counts the work between two printed lines.
export function main() {
  JSON.parse(JSON.stringify({ a: 1 }));
  for (const name of Object.keys(samples)) {
    print("start " + name + " write");
    const text = JSON.stringify(samples[name]);
    print("end " + text.length);
    print("start " + name + " read");
    JSON.parse(text);
    print("end " + text.length);
  }
  print("" + (Object.keys(encoded).length === 4));
}
