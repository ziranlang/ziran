import { print } from "ziran";
import { namespaceRequest } from "ziran/namespace/namespace.ts";

export function main() {
  const result = namespaceRequest({ op: "pwd" });
  if (result.ok) {
    print(result.cwd);
  } else {
    print(result.message);
  }
}
