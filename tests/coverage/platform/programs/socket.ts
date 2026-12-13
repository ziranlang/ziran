// Standalone websocket probe entry with the same harness finish step.

import { run as websocket } from "./websocket.ts";
import { finish } from "./harness.ts";

async function main(): Promise<void> {
  await websocket();
  await finish("platform-parity");
}

main();
