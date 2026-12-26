import { readFileSync } from "node:fs";

const module = await WebAssembly.compile(readFileSync(process.argv[2]));
const kind = Number(process.argv[3]);
const bytes = kind === 7 ? readFileSync(0) : new Uint8Array();
let offset = 0;
const instance = await WebAssembly.instantiate(module, {
  env: {
    putchar(value) {
      process.stdout.write(String.fromCharCode(value & 255));
      return value & 255;
    },
    getchar() {
      if (offset === bytes.length) {
        return -1;
      }
      return bytes[offset++];
    }
  }
});
if (kind === 0) {
  instance.exports.hello();
} else if (kind === 9) {
  instance.exports.xorshift();
} else if (kind === 7) {
  console.log(instance.exports.input() >>> 0);
} else {
  console.log(instance.exports.workload() >>> 0);
}
