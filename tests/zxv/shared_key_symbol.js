// The same key as Symbol.for, in a program that uses it.
import { key_for } from "./shared_key.c";

const key = key_for("shared.name");
console.log(typeof key, key === key_for("shared.name"), key === key_for("other"));
const record = { [key]: 1 };
console.log(record[key_for("shared.name")], record["shared.name"]);
console.log(key === Symbol.for("shared.name"), Symbol.keyFor(key));
