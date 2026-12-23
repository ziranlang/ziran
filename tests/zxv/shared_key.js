// A C module takes the shared key of a name without JavaScript's Symbol function.
import { key_for } from "./shared_key.c";

const key = key_for("shared.name");
console.log(typeof key, key === key_for("shared.name"), key === key_for("other"));
const record = { [key]: 1 };
console.log(record[key_for("shared.name")], record["shared.name"]);
