import { print } from "ziran";
import { validate } from "../../modules/json/diagnostics.c";
import { isObject, mergeObject } from "../../modules/json/json.ts";

function update(text: string) {
  const check = validate(text);
  if (!check.ok) {
    print(check.code, check.offset);
    return;
  }
  const patch: unknown = JSON.parse(text);
  if (!isObject(patch)) {
    print("Expected a settings object");
    return;
  }
  const saved = { theme: "dark", size: 12 };
  const updated = mergeObject(saved, patch);
  print(updated.theme, updated.size);
}

export function main() {
  update('{"size":16,}');
  update('{"size":16}');
}
