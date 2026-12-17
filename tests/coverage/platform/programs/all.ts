// Combined headless probe for the sdk and platform suites. It runs every
// module program in a fixed order and publishes the collected CASE lines to
// stdout and the Files workspace. The websocket program has its own entry
// because its Android provider build rejects the dependency outright.

import { run as audio } from "./audio.ts";
import { run as files } from "./files.ts";
import { run as http } from "./http.ts";
import { run as modules } from "./modules.ts";
import { run as sqlite } from "./sqlite.ts";
import { run as storage } from "./storage.ts";
import { finish } from "./harness.ts";

async function main(): Promise<void> {
  await sqlite();
  files();
  await storage();
  await http();
  await audio();
  modules();
  await finish("platform-parity");
}

main();
