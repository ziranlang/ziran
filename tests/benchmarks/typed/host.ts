import { print } from "ziran";
import { env } from "../../../modules/process/command";
import { openPinnedEmbeddedFile } from "../../../modules/embedded-app/embedded";

export function main() {
  const path = env("TYPED_GUEST");
  const digest = env("TYPED_DIGEST");
  if (!path || !digest) {
    throw new Error("Missing guest path or digest");
  }
  const app = openPinnedEmbeddedFile(path, "typed-scan", digest, () => undefined, []);
  if (!app) {
    throw new Error("Guest rejected");
  }
  print(app.command("scan"));
  print(app.command("scan"));
  app.close();
}
