import { print } from "ziran";
import { read } from "../../../modules/json/reader.c";
import { isObject, mergeObject } from "../../../modules/json/json.ts";

function update(text: string) {
  const check = read(text);
  if (!check.ok) {
    print(check.code, check.offset);
    return;
  }
  const patch: unknown = check.value;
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
  const exact = read('{"id":123456789012345678901}', {
    onNumber: (text) => text
  });
  if (exact.ok) {
    print(exact.value.id);
  }
}
