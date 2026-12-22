// Every operation that keeps a program on the browser runner must run there.
// The arguments are an image and the builtin numbers the ZX01 format allows.
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";
import { browserBuiltin } from "../../src/platform/web/operations.ts";
import { LinearMemory, Memory } from "../../src/platform/web/typed.ts";

const [image, ids] = process.argv.slice(2);
const runtime = new Runtime(decode(fs.readFileSync(image)), { write() {} });
process.on("unhandledRejection", () => {});

function message(action: () => unknown) {
  try {
    action();
    return "";
  } catch (error) {
    return String(error);
  }
}

// A builtin without a case of its own reaches the numeric fallback, which
// rejects every call unless it knows the number.
function implemented(id: number) {
  let call: (...args: number[]) => unknown;
  try {
    call = runtime.builtin(id);
  } catch {
    return false;
  }
  return [[], [1], [1, 1], [1, 1, 1]].some(
    (args) => !message(() => call(...args)).includes("numeric primitive requires")
  );
}

// C_TERMINATE would end this process and C_SYSTEM would run a shell command.
const hostActions = [91, 93];
const missing = (JSON.parse(ids) as number[]).filter(
  (id) => browserBuiltin(id) && !hostActions.includes(id) && !implemented(id)
);
const memory = Object.entries(Memory)
  .filter(([, id]) => id !== Memory.Bytes)
  .filter(([, id]) => {
    const linear = new LinearMemory();
    const address = linear.alloc(16);
    return ["", address].every((value) =>
      message(() => linear.operation(id, address, value as never, 1 as never)).includes(
        "invalid memory operation"
      )
    );
  })
  .map(([name]) => `Memory.${name}`);
console.log(JSON.stringify([...missing, ...memory]));
process.exit();
