// Poll the supplied real operation with a bounded wait; no host replies are made.
import { sleep } from "../../../../modules/process/process";

export function waitForExit(poll: any, pool: any, id: number) {
  for (let attempt = 0; attempt < 500; attempt++) {
    const state = poll(pool, id);
    if (state !== null && state.status >= 0) {
      return true;
    }
    sleep(10);
  }
  return false;
}
