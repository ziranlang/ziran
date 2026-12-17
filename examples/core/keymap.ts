import { print } from "ziran";
import * as keys from "../../modules/records/keymap.c";

export function main() {
  const map = keys.create(
    (key: any) => key.code,
    (a: any, b: any) => a.name === b.name
  );
  const first = { name: "same", code: 7 };
  keys.put(map, first, null);
  keys.put(map, { name: "same", code: 7 }, 31);
  first.name = "changed";
  first.code = 997;
  print(keys.lookup(map, { name: "changed", code: 7 }).value);
  print(keys.entries(map)[0][0].name);
  print(keys.size(map));
}
