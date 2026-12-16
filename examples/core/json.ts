import { print } from "ziran";
import { mergeObject } from "../../modules/json/json.ts";

export function main() {
  const saved = { theme: "dark", size: 12 };
  const updated = mergeObject(saved, { size: 16 });
  print(updated.theme);
  print(updated.size);
}
