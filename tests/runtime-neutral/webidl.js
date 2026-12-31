import { print } from "ziran";

export function main() {
  const input = document.createElement("input");
  input.type = "number";
  const calls = [];
  const value = {
    [Symbol.toPrimitive](hint) {
      calls.push(hint);
      if (this !== value) {
        throw Error("lost receiver");
      }
      return "23";
    }
  };
  input.valueAsNumber = value;
  if (input.value !== "23" || calls.join() !== "number") {
    throw Error("wrong hint");
  }
  input.valueAsNumber = {
    valueOf() {
      calls.push("first");
      return {};
    },
    toString() {
      calls.push("second");
      return "37";
    }
  };
  if (input.value !== "37" || calls.join() !== "number,first,second") {
    throw Error("hook order");
  }
  for (const bad of [1n, Symbol(), {}, { [Symbol.toPrimitive]: 2 }]) {
    let rejected = false;
    try {
      input.valueAsNumber = {
        [Symbol.toPrimitive]() {
          return bad;
        }
      };
    } catch (error) {
      rejected = error instanceof TypeError;
    }
    if (!rejected) {
      throw Error("accepted invalid primitive");
    }
  }
  const reason = {};
  try {
    input.valueAsNumber = {
      valueOf() {
        throw reason;
      }
    };
    throw Error("lost exception");
  } catch (error) {
    if (error !== reason) {
      throw error;
    }
  }
  const cell = new window.WebAssembly.Global(
    { value: "i64" },
    {
      valueOf() {
        return 42n;
      }
    }
  );
  if (cell.value !== 42n) {
    throw Error("wrong i64");
  }
  print("PASS Web IDL conversions and Wasm i64");
}
