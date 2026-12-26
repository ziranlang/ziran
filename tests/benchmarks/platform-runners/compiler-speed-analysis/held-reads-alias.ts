import { value as first, value as second, change } from "./held-reads-source";

function read() {
  if (typeof first === "number") {
    change((callback) => callback());
    console.log(first + 2);
    console.log(second + "!");
  }
}

read();
