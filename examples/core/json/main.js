import { print } from "ziran";
import { read } from "../../../modules/json/reader.c";
import { isObject, mergeObject } from "../../../modules/json/json.ts";

function update(text) {
  const check = read(text);
  if (!check.ok) {
    print(check.code, check.offset);
    return;
  }
  if (!isObject(check.value)) {
    print("Expected a settings object");
    return;
  }
  const saved = { theme: "dark", size: 12 };
  const updated = mergeObject(saved, check.value);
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
