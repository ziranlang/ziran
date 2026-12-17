import { print } from "ziran";
import { inspect } from "../../../modules/gltf/gltf.ts";
import { encodeUtf8 } from "../../../modules/text/utf8";

export function main() {
  const json = '{"asset":{"version":"2.0"},"nodes":[{"name":"Root"}]}';
  const model = inspect(encodeUtf8(json));
  if (model.ok) {
    print(model.nodes);
  } else {
    print(model.error);
  }
}
